#include <BitBang_LiquidCrystal_I2C.h>
#include <DIYables_Keypad.h>

#define LCD_SDA A4
#define LCD_SCL A5

#define VALOR_INICIAL_TIMER1 65336

uint8_t horas = 12;
uint8_t minutos = 0;
uint8_t segundos = 0;

unsigned long tiempoAnterior = 0;

uint8_t configurandoReloj = false;
char entradaHora[6];
uint8_t cantidadDigitos = 0;

// PARPADEO DE LUCES
unsigned long tiempoAnteriorParpadeo = 0;
uint8_t estadoParpadeo = false;

// ALARMAS DE PUERTAS
uint8_t mostrarAlarmaPuertas = false;
uint8_t estadoPuertasAnterior = 0xFF;

// ALARMAS DE GASOLINA Y TEMPERATURA
uint8_t mostrarAlarmaGasolina = false;
uint8_t mostrarAlarmaTemperatura = false;

uint8_t condicionGasolinaAnterior = false;
uint8_t condicionTemperaturaAnterior = false;

// INDICADORES CON UN SOLO POTENCIOMETRO
uint8_t nivelGas = 0;
uint8_t nivelTemp = 0;
uint8_t controlarTemperatura = false;

// ODOMETROS EN DECIMAS DE KILOMETRO
uint32_t odometroTotal = 0;
uint32_t odometroViaje = 0;

uint8_t mostrarViaje = false;
uint8_t etiquetaOdometroDibujada = false;

// CONTADOR DE PULSOS TIMER1
volatile uint32_t overflowsPendientes = 0;
volatile uint32_t overflowsTotales = 0;

// VELOCIMETRO
uint32_t pulsosAnterioresVelocidad = 0;

unsigned long tiempoAnteriorVelocidad = 0;
const unsigned long INTERVALO_VELOCIDAD_MS = 1000UL;

uint16_t velocidadKmh = 0;

// LCD
LiquidCrystal_I2C lcd(
  0x27, 20, 4, LCD_SDA, LCD_SCL
);

// TECLADO
const uint8_t FILAS = 4;
const uint8_t COLUMNAS = 4;

// Mapa correspondiente a tus conexiones.
char teclas[FILAS][COLUMNAS] = {
  {'D', 'C', 'B', 'A'},
  {'#', '9', '6', '3'},
  {'0', '8', '5', '2'},
  {'*', '7', '4', '1'}
};

uint8_t pinesFilas[FILAS] = {
  0, 1, 2, 3
};

// El cable que estaba en D5 ahora va en A1.
uint8_t pinesColumnas[COLUMNAS] = {
  4, A1, 6, 7
};

DIYables_Keypad teclado = DIYables_Keypad(
  makeKeymap(teclas),
  pinesFilas,
  pinesColumnas,
  FILAS,
  COLUMNAS
);

// CARACTERES DE LOS MEDIDORES
uint8_t cuadroVacio[8] = {
  0b11111,
  0b10001,
  0b10001,
  0b10001,
  0b10001,
  0b10001,
  0b10001,
  0b11111
};

uint8_t cuadroLleno[8] = {
  0b11111,
  0b11111,
  0b11111,
  0b11111,
  0b11111,
  0b11111,
  0b11111,
  0b11111
};

// =====================================
// SALIDAS DE DIRECCIONALES
//
// Estado 0x00: apagadas.
// Estado 0x02: izquierda, D12.
// Estado 0x01: derecha, D13.
// Estado 0x03: ambas.
// =====================================

void direccionales(uint8_t estado) {
  PORTB = (PORTB & ~0x30)
        | ((estado & 0x02) << 3)
        | ((estado & 0x01) << 5);
}

// =====================================
// LECTURA ADC
// =====================================

uint16_t leerADC(uint8_t canal) {
  ADMUX = (ADMUX & 0xF0) | (canal & 0x0F);

  ADCSRA |= (1 << ADSC);

  while (ADCSRA & (1 << ADSC));

  return ADC;
}

// =====================================
// RELOJ
// =====================================

void actualizarReloj() {
  if (configurandoReloj) return;

  unsigned long tiempoActual = millis();

  if (tiempoActual - tiempoAnterior >= 1000) {
    tiempoAnterior += 1000;

    segundos++;

    if (segundos >= 60) {
      segundos = 0;
      minutos++;

      if (minutos >= 60) {
        minutos = 0;
        horas++;

        if (horas >= 24) {
          horas = 0;
        }
      }
    }

    lcd.setCursor(0, 0);

    if (horas < 10) lcd.print("0");
    lcd.print(horas);
    lcd.print(":");

    if (minutos < 10) lcd.print("0");
    lcd.print(minutos);
    lcd.print(":");

    if (segundos < 10) lcd.print("0");
    lcd.print(segundos);
  }
}

void mostrarEntradaHora() {
  lcd.setCursor(0, 0);
  lcd.print("Hora: ");

  for (uint8_t i = 0; i < 6; i++) {
    if (i < cantidadDigitos) {
      lcd.print(entradaHora[i]);
    } else {
      lcd.print("_");
    }

    if (i == 1 || i == 3) {
      lcd.print(":");
    }
  }

  lcd.print("      ");
}

uint8_t horaValida() {
  uint8_t h = (entradaHora[0] - '0') * 10
            + (entradaHora[1] - '0');

  uint8_t m = (entradaHora[2] - '0') * 10
            + (entradaHora[3] - '0');

  uint8_t s = (entradaHora[4] - '0') * 10
            + (entradaHora[5] - '0');

  return h < 24 && m < 60 && s < 60;
}

// =====================================
// FUNCIONES DEL TECLADO
// =====================================

void procesarTecla(char tecla) {
  // #: seleccionar gasolina o temperatura.
  if (tecla == '#' && !configurandoReloj) {
    controlarTemperatura = !controlarTemperatura;
    return;
  }

  // B: cambiar entre odometros.
  if (tecla == 'B' && !configurandoReloj) {
    mostrarViaje = !mostrarViaje;
    etiquetaOdometroDibujada = false;
    actualizarOdometroLCD();
    return;
  }

  // C: reiniciar odometro de viaje.
  if (tecla == 'C' && !configurandoReloj) {
    if (mostrarViaje) {
      odometroViaje = 0;
      actualizarOdometroLCD();
    }
    return;
  }

  // D: descartar alarmas y regresar al odometro.
  if (tecla == 'D' && !configurandoReloj) {
    mostrarAlarmaPuertas = false;
    mostrarAlarmaGasolina = false;
    mostrarAlarmaTemperatura = false;

    etiquetaOdometroDibujada = false;
    actualizarOdometroLCD();
    return;
  }

  // A: entrar al ajuste o guardar la hora.
  if (tecla == 'A') {
    if (!configurandoReloj) {
      configurandoReloj = true;
      cantidadDigitos = 0;
      mostrarEntradaHora();
    }
    else if (cantidadDigitos == 6 && horaValida()) {
      horas = (entradaHora[0] - '0') * 10
            + (entradaHora[1] - '0');

      minutos = (entradaHora[2] - '0') * 10
              + (entradaHora[3] - '0');

      segundos = (entradaHora[4] - '0') * 10
               + (entradaHora[5] - '0');

      tiempoAnterior = millis();
      configurandoReloj = false;

      lcd.setCursor(0, 0);
      lcd.print("                    ");

      lcd.setCursor(0, 0);

      if (horas < 10) lcd.print("0");
      lcd.print(horas);
      lcd.print(":");

      if (minutos < 10) lcd.print("0");
      lcd.print(minutos);
      lcd.print(":");

      if (segundos < 10) lcd.print("0");
      lcd.print(segundos);
    }
  }
  else if (configurandoReloj && tecla == '*') {
    cantidadDigitos = 0;
    mostrarEntradaHora();
  }
  else if (configurandoReloj &&
           tecla >= '0' && tecla <= '9' &&
           cantidadDigitos < 6) {
    entradaHora[cantidadDigitos] = tecla;
    cantidadDigitos++;
    mostrarEntradaHora();
  }
}

// =====================================
// PANTALLA DE ODOMETROS
// =====================================

void actualizarOdometroLCD() {
  if (mostrarAlarmaPuertas ||
      mostrarAlarmaGasolina ||
      mostrarAlarmaTemperatura) return;

  if (!etiquetaOdometroDibujada) {
    lcd.setCursor(0, 1);
    lcd.print("                    ");
    lcd.setCursor(0, 1);

    if (mostrarViaje) {
      lcd.print("VIAJE:");
    } else {
      lcd.print("TOTAL:");
    }

    etiquetaOdometroDibujada = true;
  }

  lcd.setCursor(6, 1);

  if (mostrarViaje) {
    lcd.print(odometroViaje / 10);
    lcd.print(".");
    lcd.print(odometroViaje % 10);
  } else {
    // Mostrar solo kilometros completos: 0, 1, 2, ...
    lcd.print(odometroTotal / 10);
  }

  lcd.print(" km    ");
}

// =====================================
// ALARMAS
// =====================================

void actualizarAlarmaPuertas(uint8_t estadoPuertas) {
  if (estadoPuertas == estadoPuertasAnterior) return;

  estadoPuertasAnterior = estadoPuertas;

  lcd.setCursor(0, 1);
  lcd.print("                    ");

  mostrarAlarmaPuertas = true;
  etiquetaOdometroDibujada = false;

  lcd.setCursor(0, 1);

  switch (estadoPuertas) {
    case 1:
      lcd.print("**PUERTA IZQUIERDA**");
      break;

    case 2:
      lcd.print("**PUERTA DERECHA**");
      break;

    case 3:
      lcd.print("**PUERTAS ABIERTAS**");
      break;

    default:
      mostrarAlarmaPuertas = false;
      etiquetaOdometroDibujada = false;
      actualizarOdometroLCD();
      break;
  }
}

void actualizarAlarmaGasolina(uint8_t nivelGas) {
  uint8_t gasolinaBaja = (nivelGas <= 1);

  if (gasolinaBaja && !condicionGasolinaAnterior) {
    if (!mostrarAlarmaPuertas &&
        !mostrarAlarmaGasolina &&
        !mostrarAlarmaTemperatura) {
      mostrarAlarmaGasolina = true;
      etiquetaOdometroDibujada = false;

      lcd.setCursor(0, 1);
      lcd.print("                    ");
      lcd.setCursor(0, 1);
      lcd.print("**GASOLINA BAJA**");
    }
  }

  condicionGasolinaAnterior = gasolinaBaja;
}

void actualizarAlarmaTemperatura(uint8_t nivelTemp) {
  uint8_t temperaturaAlta = (nivelTemp >= 4);

  if (temperaturaAlta && !condicionTemperaturaAnterior) {
    if (!mostrarAlarmaPuertas &&
        !mostrarAlarmaGasolina &&
        !mostrarAlarmaTemperatura) {
      mostrarAlarmaTemperatura = true;
      etiquetaOdometroDibujada = false;

      lcd.setCursor(0, 1);
      lcd.print("                    ");
      lcd.setCursor(0, 1);
      lcd.print("**TEMP ALTA**");
    }
  }

  condicionTemperaturaAnterior = temperaturaAlta;
}

// =====================================
// CONTADOR DE PULSOS
// =====================================

ISR(TIMER1_OVF_vect) {
  TCNT1 = VALOR_INICIAL_TIMER1;

  overflowsPendientes++;
  overflowsTotales++;
}

uint32_t leerPulsosAcumulados() {
  // Guardar el estado previo de las interrupciones.
  uint8_t estadoSREG = SREG;
  cli();

  uint32_t bloques = overflowsTotales;
  uint16_t contador = TCNT1;
  uint8_t pendiente = TIFR1 & (1 << TOV1);

  // Si se desbordo entre las lecturas, tomar el contador posterior.
  // La ISR aun no ha recargado TCNT1 en este caso.
  if (pendiente) {
    contador = TCNT1;
  }

  SREG = estadoSREG;

  if (pendiente) {
    return (bloques + 1UL) * 200UL + contador;
  }

  return bloques * 200UL
       + (uint16_t)(contador - VALOR_INICIAL_TIMER1);
}

void procesarOdometro() {
  uint32_t pulsosCompletos;

  cli();

  pulsosCompletos = overflowsPendientes;
  overflowsPendientes = 0;

  sei();

  if (pulsosCompletos > 0) {
    odometroTotal += pulsosCompletos;
    odometroViaje += pulsosCompletos;

    actualizarOdometroLCD();
  }
}

// =====================================
// VELOCIDAD: CONTEO POR INTERVALOS DE UN SEGUNDO
// =====================================

void actualizarVelocidad() {
  unsigned long tiempoActual = millis();
  unsigned long tiempoTranscurrido =
      tiempoActual - tiempoAnteriorVelocidad;

  // Medir durante al menos un segundo, sin detener el programa.
  if (tiempoTranscurrido < INTERVALO_VELOCIDAD_MS) {
    return;
  }

  uint32_t pulsosActuales = leerPulsosAcumulados();
  uint32_t pulsosNuevos =
      pulsosActuales - pulsosAnterioresVelocidad;

  pulsosAnterioresVelocidad = pulsosActuales;
  tiempoAnteriorVelocidad = tiempoActual;

  // 200 pulsos = 0.1 km; 2000 pulsos = 1 km.
  // km/h = pulsos * 1800 / tiempo en milisegundos.
  // Usar el tiempo real evita el error si el LCD retrasa la lectura.
  // El intervalo ya comprobado garantiza un divisor distinto de cero.
  uint64_t resultado =
      ((uint64_t)pulsosNuevos * 1800ULL + tiempoTranscurrido / 2UL)
      / tiempoTranscurrido;

  velocidadKmh = (resultado > 999ULL) ? 999 : (uint16_t)resultado;

  // Actualizar solo una vez por intervalo.
  lcd.setCursor(0, 2);
  lcd.print("VEL:");
  if (velocidadKmh < 100) lcd.print("0");
  if (velocidadKmh < 10) lcd.print("0");
  lcd.print(velocidadKmh);
  lcd.print(" km/h");
}

// =====================================
// CONFIGURACION
// =====================================

void setup() {
  // A0: potenciometro.
  // A1: cable del teclado que antes estaba en D5.
  // A2: puerta derecha.
  // A3: puerta izquierda.
  // A0, A2 y A3: entradas. Conservar A1 para el teclado.
  DDRC &= ~0x0D;
  PORTC = (PORTC & ~0x0D) | 0x0C;

  // Restaurar la columna del teclado en A1 como salida en HIGH.
  digitalWrite(A1, HIGH);
  pinMode(A1, OUTPUT);

  // D8: llave.
  // D9: interruptor izquierdo.
  // D10: interruptor derecho.
  // D11: interruptor de emergencia.
  // D12: LED izquierdo.
  // D13: LED derecho.
  DDRB = (DDRB & ~0x3F) | 0x30;
  PORTB = (PORTB & ~0x3F) | 0x0F;

  direccionales(0x00);

  // ADC
  ADMUX = (1 << REFS0);

  ADCSRA = (1 << ADEN)
         | (1 << ADPS2)
         | (1 << ADPS1)
         | (1 << ADPS0);

  DIDR0 |= (1 << ADC0D);

  // D5 / T1: entrada de pulsos.
  DDRD &= ~(1 << DDD5);
  PORTD &= ~(1 << PORTD5);

  // TIMER1
  TCCR1A = 0;
  TCCR1B = 0;

  TCNT1 = VALOR_INICIAL_TIMER1;

  TIFR1 = (1 << TOV1);
  TIMSK1 |= (1 << TOIE1);

  // Contador externo por flanco descendente.
  TCCR1B = (1 << CS12) | (1 << CS11);

  // LCD
  lcd.begin();
  lcd.clear();
  lcd.backlight();

  lcd.createChar(0, cuadroVacio);
  lcd.createChar(1, cuadroLleno);

  actualizarOdometroLCD();

  lcd.setCursor(0, 2);
  lcd.print("VEL:000 km/h");

  lcd.setCursor(0, 3);
  lcd.print("GAS:");

  lcd.setCursor(11, 3);
  lcd.print("TEMP:");

  pulsosAnterioresVelocidad = leerPulsosAcumulados();
  tiempoAnteriorVelocidad = millis();
}

// =====================================
// PROGRAMA PRINCIPAL
// =====================================

void loop() {
  // POTENCIOMETRO UNICO EN A0
  uint16_t valorADC = leerADC(0);

  if (controlarTemperatura) {
    nivelTemp = ((uint32_t)valorADC * 5UL) / 1023UL;
  } else {
    nivelGas = ((uint32_t)valorADC * 7UL) / 1023UL;
  }

  // BARRA DE GASOLINA
  for (uint8_t i = 0; i < 6; i++) {
    lcd.setCursor(4 + i, 3);

    if (i < nivelGas) {
      lcd.write((uint8_t)1);
    } else {
      lcd.write((uint8_t)0);
    }
  }

  // BARRA DE TEMPERATURA
  for (uint8_t i = 0; i < 4; i++) {
    lcd.setCursor(16 + i, 3);

    if (i < nivelTemp) {
      lcd.write((uint8_t)1);
    } else {
      lcd.write((uint8_t)0);
    }
  }

  actualizarReloj();
  procesarOdometro();
  actualizarVelocidad();

  // INTERRUPTORES: ACTIVOS AL CONECTAR A GND
  uint8_t llave = (PINB & 0x01) == 0;
  uint8_t emergencia = (PINB & 0x08) == 0;

  uint8_t izquierda = (~PINB & 0x02) >> 1;
  uint8_t derecha = (~PINB & 0x04) >> 2;

  // TECLADO
  char tecla = teclado.getKey();

  if (tecla) {
    procesarTecla(tecla);
  }

  // PUERTAS
  uint8_t estadoPuertas = 0;

  if (!(PINC & (1 << PINC2))) {
    estadoPuertas |= 0x02;
  }

  if (!(PINC & (1 << PINC3))) {
    estadoPuertas |= 0x01;
  }

  actualizarAlarmaGasolina(nivelGas);
  actualizarAlarmaTemperatura(nivelTemp);
  actualizarAlarmaPuertas(estadoPuertas);

  // =====================================
  // NUEVO CONTROL DE LUCES
  //
  // Emergencia ON: ambos parpadean.
  // Emergencia OFF: se desactiva.
  // Con llave: izquierda o derecha parpadean.
  // =====================================

  static uint8_t entradaCandidata = 0;
  static uint8_t entradaEstable = 0;
  static unsigned long inicioCambio = 0;

  // 0: apagado.
  // 1: izquierda.
  // 2: derecha.
  // 3: emergencia.
  static uint8_t modoAnterior = 0;

  unsigned long ahora = millis();

  uint8_t entradaActual =
      (llave      ? 0x01 : 0)
    | (izquierda  ? 0x02 : 0)
    | (derecha    ? 0x04 : 0)
    | (emergencia ? 0x08 : 0);

  // Antirrebote sin detener el programa.
  if (entradaActual != entradaCandidata) {
    entradaCandidata = entradaActual;
    inicioCambio = ahora;
  }

  if (ahora - inicioCambio >= 30) {
    entradaEstable = entradaCandidata;
  }

  uint8_t modoActual = 0;

  // Emergencia tiene prioridad y no necesita llave.
  if (entradaEstable & 0x08) {
    modoActual = 3;
  }
  else if (entradaEstable & 0x01) {
    uint8_t seleccion = entradaEstable & 0x06;

    if (seleccion == 0x02) {
      modoActual = 1;
    }
    else if (seleccion == 0x04) {
      modoActual = 2;
    }
  }

  // Encender inmediatamente al cambiar de funcion.
  if (modoActual != modoAnterior) {
    modoAnterior = modoActual;
    estadoParpadeo = (modoActual != 0);
    tiempoAnteriorParpadeo = ahora;
  }

  // 500 ms encendido y 500 ms apagado.
  if (modoActual != 0 &&
      ahora - tiempoAnteriorParpadeo >= 500) {
    tiempoAnteriorParpadeo = ahora;
    estadoParpadeo = !estadoParpadeo;
  }

  if (modoActual == 0 || !estadoParpadeo) {
    direccionales(0x00);
  }
  else if (modoActual == 1) {
    direccionales(0x02);
  }
  else if (modoActual == 2) {
    direccionales(0x01);
  }
  else {
    direccionales(0x03);
  }
}
