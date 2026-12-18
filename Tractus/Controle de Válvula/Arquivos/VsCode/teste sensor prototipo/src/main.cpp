#include <Arduino.h>

// ============================================================================
// MAPA DE PINOS - ARDUINO NANO (BANCADA)
// ============================================================================
const uint8_t PIN_FLOW_SENSOR = 2;   // D2 (INT0) - Pulso do sensor de vazão (5V)
const uint8_t PIN_VALVE_PWM   = 11;  // D11 (Timer2) - PWM para estágio NPN+PNP (0-10V)
const uint8_t PIN_PRESSURE    = A6;  // A0 - Shunt 150 ohm (4-20 mA -> 0.6V a 3.0V)
const uint8_t PIN_POT         = A2;  // A1 - Potenciômetro de setpoint (0-5V)

// ============================================================================
// PARÂMETROS DE CALIBRAÇÃO E CONTROLE
// ============================================================================
// Par de Transistores NPN - PNP
const bool INVERT_PWM = false; // Se for somente o NPN, mude para true

// Fator K do sensor de vazão: Freq (Hz) = K * Q (L/min)
// YF-S201 típico = 7.5 | YF-B1 típico = 11.0 (ajuste conforme o seu modelo)
const float FLOW_K_FACTOR = 7.5f;

// Faixa do transdutor de pressão 4-20 mA (ajuste se não for 0 a 10 bar)
const float PRESSURE_MIN_BAR = 0.0f;
const float PRESSURE_MAX_BAR = 10.0f;
const float SHUNT_RESISTOR   = 150.0f; // Ohms
const float ADC_VREF         = 5.0f;   // Tensão de referência do Arduino Nano (5V)

// Vazão máxima desejada quando o potenciômetro estiver em 100% (L/min)
const float MAX_SETPOINT_LPM = 20.0f;

// Intervalo de atualização de cálculo e telemetria (ms)
const unsigned long SAMPLE_INTERVAL_MS = 500;

// ============================================================================
// VARIÁVEIS GLOBAIS
// ============================================================================
volatile uint32_t pulseCount = 0;
unsigned long lastSampleTime = 0;

// Declaração antecipada da função auxiliar
void writeValvePwm(uint8_t duty);

// Rotina de interrupção (ISR) para contar cada pulso do sensor de vazão
void IRAM_ATTR_COMPAT() {
  pulseCount++;
}

// ============================================================================
// CONFIGURAÇÃO INICIAL
// ============================================================================
void setup() {
  Serial.begin(115200);

  pinMode(PIN_FLOW_SENSOR, INPUT_PULLUP);
  pinMode(PIN_VALVE_PWM, OUTPUT);

  // Aumenta a frequência PWM do pino D11 (Timer2) de 490 Hz para ~31.37 kHz
  // Melhora muito a filtragem do RC (10k + 10uF) e evita ruído/vibração na válvula
  TCCR2B = (TCCR2B & 0b11111000) | 0x01;

  // Garante válvula fechada na inicialização
  writeValvePwm(0);

  // Interrupção na borda de descida (funciona bem com saída Hall open-collector)
  attachInterrupt(digitalPinToInterrupt(PIN_FLOW_SENSOR), IRAM_ATTR_COMPAT, FALLING);

  Serial.println(F("=== TESTE DE BANCADA: VALVULA + FLUXO + PRESSAO ==="));
  Serial.println(F("Pot(%) | Setpoint(L/min) | Vazao(L/min) | Corrente(mA) | Pressao(bar) | PWM"));
  lastSampleTime = millis();
}

// ============================================================================
// LOOP PRINCIPAL
// ============================================================================
void loop() {
  unsigned long now = millis();

  if (now - lastSampleTime >= SAMPLE_INTERVAL_MS) {
    unsigned long elapsedMs = now - lastSampleTime;
    lastSampleTime = now;

    // 1. Leitura segura da contagem de pulsos
    noInterrupts();
    uint32_t pulses = pulseCount;
    pulseCount = 0;
    interrupts();

    float freqHz = (pulses * 1000.0f) / (float)elapsedMs;
    float flowLpm = freqHz / FLOW_K_FACTOR;

    // 2. Leitura do transdutor de pressão (média de 16 amostras para reduzir ruído)
    uint32_t adcPressureSum = 0;
    for (uint8_t i = 0; i < 16; i++) {
      adcPressureSum += analogRead(PIN_PRESSURE);
    }
    float voltageShunt = ((adcPressureSum / 16.0f) / 1023.0f) * ADC_VREF;
    float currentMa    = (voltageShunt / SHUNT_RESISTOR) * 1000.0f;

    float pressureBar = 0.0f;
    if (currentMa >= 3.8f) {
      pressureBar = ((currentMa - 4.0f) / 16.0f) * (PRESSURE_MAX_BAR - PRESSURE_MIN_BAR) + PRESSURE_MIN_BAR;
      if (pressureBar < 0.0f) pressureBar = 0.0f;
    }

    // 3. Leitura do potenciômetro (A1) para abertura proporcional direta na bancada
    uint32_t adcPotSum = 0;
    for (uint8_t i = 0; i < 16; i++) {
      adcPotSum += analogRead(PIN_POT);
    }
    float potRatio = (adcPotSum / 16.0f) / 1023.0f; // 0.0 a 1.0
    float setpointLpm = potRatio * MAX_SETPOINT_LPM;

    // Converte abertura desejada (0-100%) em duty cycle (0-255)
    uint8_t pwmDuty = (uint8_t)round(potRatio * 255.0f * 10/12 );
    writeValvePwm(pwmDuty);

    // 4. Impressão no Monitor Serial (115200 bps)
    Serial.print(potRatio * 100.0f, 1);
    Serial.print(F("%\t| "));
    Serial.print(setpointLpm, 2);
    Serial.print(F(" L/min\t| "));
    Serial.print(flowLpm, 2);
    Serial.print(F(" L/min\t| "));
    Serial.print(currentMa, 2);
    Serial.print(F(" mA\t| "));
    Serial.print(pressureBar, 2);
    Serial.print(F(" bar\t| "));
    Serial.println(pwmDuty);
  }
}

// ============================================================================
// FUNÇÃO AUXILIAR DE ESCRITA PWM
// ============================================================================
void writeValvePwm(uint8_t duty) {
  uint8_t outDuty = INVERT_PWM ? (255 - duty) : duty;
  analogWrite(PIN_VALVE_PWM, outDuty);
}
