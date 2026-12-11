#include <Arduino.h>

// --- PINOS (Arduino Nano ATmega328P) ---
const int PINO_PRESSAO = A6;      // Sensor de pressao 4-20mA (shunt 148.5R)
const int PINO_SETPOINT_POT = A2; // Potenciometro para ajuste do setpoint de fluxo (0-5V)
const int PINO_FLUXO = 2;         // Sensor YF-S201 (D2 = INT0 para interrupcao)
const int PINO_VALVULA_PWM = 3;   // Saida PWM (D3) -> Filtro RC -> Amp-Op -> 0-10V

// --- CALIBRAÇÃO DE HARDWARE ---
const float TENSAO_REF = 4.76;       // Valor medido no pino 5V do Nano com multímetro
const float RESISTOR_SHUNT = 148.5;  // Valor medido no resistor shunt de 150 Ohm
const int RESOLUCAO_ADC = 1023;

// --- ESCALA DO SENSOR DE PRESSÃO (0 a 10 bar) ---
const float CORRENTE_MIN = 3.93;     // Offset de zero calibrado - valor definido empiricamente
const float CORRENTE_MAX = 20.00;
const float PRESSAO_MIN = 0.0;
const float PRESSAO_MAX = 10.0;

// --- CONFIGURAÇÃO DO SENSOR DE FLUXO (YF-S201) ---
// Formula padrao YF-S201: Frequencia (Hz) = 7.5 * Vazao (L/min)
const float FATOR_K_FLUXO = 7.5;
volatile unsigned long pulsosFluxo = 0;

// --- ESCALA DO SETPOINT DE FLUXO VIA POTENCIÔMETRO ---
const float FLUXO_SP_MIN = 0.0;   // Vazao minima no inicio do curso (L/min)
const float FLUXO_SP_MAX = 20.0;  // Vazao maxima no fim do curso (L/min) - ajuste conforme sua linha
const float PRESSAO_MAX_SEGURANCA = 8.5; // Limite de seguranca (bar) para cortar a valvula

// Ganhos do controlador PI (ajuste fino na bancada)
float Kp = 18.0;
float Ki = 10.0;

float integral = 0.0;
unsigned long ultimoTempo = 0;

// Rotina de interrupcao: conta cada pulso do YF-S201 em segundo plano
void contarPulso() {
  pulsosFluxo++;
}

// Le o potenciometro com media simples para evitar oscilacao no setpoint
float lerSetpointFluxo() {
  long soma = 0;
  for (int i = 0; i < 15; i++) {
    soma += analogRead(PINO_SETPOINT_POT);
    delayMicroseconds(100);
  }
  float adcMedio = soma / 15.0;
  return (adcMedio / RESOLUCAO_ADC) * (FLUXO_SP_MAX - FLUXO_SP_MIN) + FLUXO_SP_MIN;
}

void setup() {
  Serial.begin(115200);
  pinMode(PINO_PRESSAO, INPUT);
  pinMode(PINO_SETPOINT_POT, INPUT);
  pinMode(PINO_FLUXO, INPUT_PULLUP); // Pull-up interno estabiliza o sinal Hall do YF-S201
  pinMode(PINO_VALVULA_PWM, OUTPUT);

  analogWrite(PINO_VALVULA_PWM, 0); // Inicia com valvula fechada (0V)
  attachInterrupt(digitalPinToInterrupt(PINO_FLUXO), contarPulso, RISING);

  ultimoTempo = millis();
  Serial.println("=== Controle de Fluxo (Setpoint Potenciometro) + Pressao ===");
}

void loop() {
  unsigned long agora = millis();
  float dt = (agora - ultimoTempo) / 1000.0;

  // Executa a leitura e o controle a cada 250 ms (4 Hz)
  if (dt >= 0.25) {
    ultimoTempo = agora;

    // 1. LEITURA DE FLUXO (Captura atomica dos pulsos)
    noInterrupts();
    unsigned long pulsos = pulsosFluxo;
    pulsosFluxo = 0;
    interrupts();

    float frequencia_Hz = pulsos / dt;
    float vazao_Lmin = frequencia_Hz / FATOR_K_FLUXO;

    // 2. LEITURA DO SETPOINT NO POTENCIÔMETRO
    float setpointFluxo_Lmin = lerSetpointFluxo();

    // 3. LEITURA DE PRESSÃO
    long somaADC = 0;
    for (int i = 0; i < 30; i++) {
      somaADC += analogRead(PINO_PRESSAO);
      delayMicroseconds(200);
    }
    float adcMedio = somaADC / 30.0;
    float tensao = (adcMedio / RESOLUCAO_ADC) * TENSAO_REF;
    float corrente_mA = (tensao / RESISTOR_SHUNT) * 1000.0;

    bool falhaSensorPressao = (corrente_mA < 3.5);
    float pressao_bar = 0.0;

    if (!falhaSensorPressao) {
      pressao_bar = (corrente_mA - CORRENTE_MIN) * (PRESSAO_MAX - PRESSAO_MIN) / (CORRENTE_MAX - CORRENTE_MIN) + PRESSAO_MIN;
      if (pressao_bar < 0.0) pressao_bar = 0.0;
    }

    // 4. CONTROLE DA VÁLVULA PELO FLUXO + INTERTRAVAMENTO DE PRESSÃO
    int pwmSaida = 0;

    if (falhaSensorPressao || pressao_bar >= PRESSAO_MAX_SEGURANCA || setpointFluxo_Lmin < 0.1) {
      // Fecha totalmente se houver falha, sobrepressao ou potenciometro zerado
      pwmSaida = 0;
      integral = 0.0;
    } else {
      float erroFluxo = setpointFluxo_Lmin - vazao_Lmin;

      integral += erroFluxo * dt;
      integral = constrain(integral, 0.0, 255.0 / Ki); // Anti-windup

      float saidaPI = (Kp * erroFluxo) + (Ki * integral);
      pwmSaida = constrain((int)saidaPI, 0, 255);
    }

    analogWrite(PINO_VALVULA_PWM, pwmSaida);

    // 5. TELEMETRIA NO MONITOR SERIAL
    Serial.print("SP Fluxo: ");
    Serial.print(setpointFluxo_Lmin, 2);
    Serial.print(" L/min | Fluxo: ");
    Serial.print(vazao_Lmin, 2);
    Serial.print(" L/min | Pressao: ");

    if (falhaSensorPressao) {
      Serial.print("ERRO (<3.5mA)");
    } else {
      Serial.print(pressao_bar, 2);
      Serial.print(" bar");
    }

    Serial.print(" | PWM Valvula: ");
    Serial.println(pwmSaida);
  }
}