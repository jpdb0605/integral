#include <Arduino.h>

// ============================================================================
// MAPA DE PINOS - ARDUINO NANO (BANCADA)
// ============================================================================
const uint8_t PIN_FLOW_SENSOR = 2;   // D2 (INT0) - Pulso do sensor de vazão (5V)
const uint8_t PIN_VALVE_PWM   = 11;  // D11 (Timer2) - PWM para estágio NPN+PNP (0-10V)
const uint8_t PIN_PRESSURE    = A0;  // A0 - Shunt 150 ohm (4-20 mA -> 0.6V a 3.0V)
const uint8_t PIN_POT         = A1;  // A1 - Potenciômetro de setpoint (0-5V)

// ============================================================================
// PARÂMETROS DE CALIBRAÇÃO E CONTROLE
// ============================================================================
// Se usar apenas 1 NPN (inversor), mude para true. Com par NPN+PNP, mantenha false.
const bool INVERT_PWM = false;

// Fator K do sensor de vazão: Freq (Hz) = K * Q (L/min)
// YF-S201 típico = 7.5 | YF-B1 típico = 11.0 (ajuste conforme o seu modelo)
const float FLOW_K_FACTOR = 7.5f;

// Faixa do transdutor de pressão 4-20 mA (ajuste se não for 0 a 10 bar)
const float PRESSURE_MIN_BAR = 0.0f;
const float PRESSURE_MAX_BAR = 10.0f;
const float SHUNT_RESISTOR   = 150.0f; // Ohms
const float ADC_VREF         = 5.0f;   // Tensão de referência do Arduino Nano (5V)

// Vazão máxima desejada quando o potenciômetro estiver em 100% (L/min)
const float MAX_SETPOINT_LPM = 15.0f;

// Intervalo de atualização de cálculo e telemetria (ms)
const unsigned long SAMPLE_INTERVAL_MS = 500;

// ============================================================================
// VARIÁVEIS GLOBAIS
// ============================================================================
volatile uint32_t pulseCount = 0;
unsigned long lastSampleTime = 0;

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

  // Aumenta a frequência PWM do pino D11 (Timer2
