// ==================== Configuración de Blynk ====================
#define BLYNK_TEMPLATE_ID        "TMPL2prsV68H-"
#define BLYNK_TEMPLATE_NAME      "Micro Greenhouse RGB"
#define BLYNK_AUTH_TOKEN         "XG_FGVTpxGSUx0n3sT7Maf-1kyFDTo8B"
#define BLYNK_PRINT              Serial

// ==================== Librerías ====================
#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <DHT.h>
#include <Adafruit_NeoPixel.h>
#include <ModbusMaster.h>
#include <Wire.h>
#include <LiquidCrystal_PCF8574.h>

// ==================== Configuración de Red ====================
char red[]       = "Diego";
char contrasena[] = "password";

// ==================== Pines ====================
const int LED_PIN       = 2;   // NeoPixel data
const int VENT_PWM_PIN  = 5;   // PWM ventilador
const int DHT_PIN       = 14;  // DHT11
const int BOMBA_PIN     = 18;  // Bomba de agua
const int NIV_PIN       = 19;  // Sensor de nivel (float)
const int FC28_PIN      = 32;  // FC-28 humedad de suelo

// Pines RS485 (NPK)
const int RXD2   = 16;
const int TXD2   = 17;
const int RE_DE  = 4;   // Control RE/DE RS485

// ==================== Configuración PWM ====================
const int frec    = 25000;  // 25 kHz
const int pwm_ch  = 0;
const int resol  = 8;       // 8 bits

// ==================== Calibración FC-28 ====================
const int FC28_HUM  = 1100;  // Lectura en suelo completamente húmedo
const int FC28_SECO = 4095;  // Lectura en suelo completamente seco
int raw = 0;      // Valor crudo de analogRead()
int suelo_hum  = 0;       // Humedad (%)

// ==================== Creación de Objetos ====================
#define DHTTYPE DHT11
DHT dht(DHT_PIN, DHTTYPE);

const int NUMPIXELES = 16;
Adafruit_NeoPixel pixels(NUMPIXELES, LED_PIN, NEO_GRB + NEO_KHZ800);

ModbusMaster node;
BlynkTimer  timer;

LiquidCrystal_PCF8574 lcd(0x27);  // Dirección 0x27 de tu módulo I2C

// ==================== Variables de Estado ====================
bool estabaDesconectado        = false;
bool notificacionNivelEnviada  = false;

bool modoAutomatico        = true;  // V11: Auto (true) / Manual (false)
bool bombaManual           = false; // V12: ON/OFF
int  ventiladorManualPWM   = 0;     // V13: 0–255

int  brillo       = 128; // V9
int  color_selec  = 0;   // V10

unsigned long germStartMillis = 0;
unsigned long lastRiegoMillis = 0;

// ===== Variables para paginación del LCD =====
uint8_t  lcdPage            = 0;
const unsigned long PAGE_INTERVAL = 3000; // 3 s

// ==================== Estructuras para Lógica Difusa ====================
struct FuzzySet {
  const char* nombre;
  float (*mf)(float, float, float, float, float);
  float p[4];
};
struct bombaRegla { int suelo_hum, hum, temp, bomba; };
struct ventRegla  { int temp, vent; };

// ==================== Funciones de Membresía ====================
float trapmf(float x, float a, float b, float c, float d) {
  if (x < a || x > d) return 0.0;
  if (x <= b) return (b == a) ? 1.0 : (x - a) / (b - a);
  if (x <= c) return 1.0;
  return (d == c) ? 1.0 : (d - x) / (d - c);
}
float trimf(float x, float a, float b, float c, float d) {
  (void)d; // no usado
  if (x < a || x > c) return 0.0;
  if (x == b) return 1.0;
  return (x < b) ? (x - a) / (b - a) : (c - x) / (c - b);
}
float computeMF(const FuzzySet &fs, float v) {
  return fs.mf(v, fs.p[0], fs.p[1], fs.p[2], fs.p[3]);
}
const char* fuzzyLabel(float output, FuzzySet* sets, int count) {
  float max_mu = 0.0;
  const char* best = "Desconocido";
  for (int i = 0; i < count; i++) {
    float mu = computeMF(sets[i], output);
    if (mu > max_mu) {
      max_mu = mu;
      best = sets[i].nombre;
    }
  }
  return best;
}

// ==================== Conjuntos Difusos ====================
FuzzySet suelo_humMFs[] = {
  {"Muy Bajo",  trapmf, {  0,   0,  15,  25}},
  {"Bajo",      trimf,  { 20, 27.5, 35,   0}},
  {"Ideal",     trimf,  { 30,   35, 40,   0}},
  {"Alto",      trimf,  { 38,   45, 52,   0}},
  {"Muy Alto",  trapmf, { 50,   60,100,100}}
};
FuzzySet humMFs[] = {
  {"Bajo",      trapmf, {  0,   0,  50,  60}},
  {"Moderado",  trimf,  { 55,   65, 75,   0}},
  {"Alto",      trapmf, { 70,   80,100,100}}
};
FuzzySet tempMFsBomba[] = {
  {"Bajo",      trapmf, {  0,   0,  20, 25}},
  {"Moderado",  trimf,  {21.5,28.5,35.5, 0}},
  {"Alto",      trapmf, { 32,  35.5,50, 50}}
};
FuzzySet bombaMFs[] = {
  {"Nada",      trapmf, {  0,    0,  2.5,  5}},
  {"Bajo",      trimf,  {2.5,   5,   7.5,  0}},
  {"MedioBajo", trimf,  {  5,  7.5,10,    0}},
  {"MedioAlto", trimf,  {7.5,  10,  12.5, 0}},
  {"Alto",      trapmf, {10,   12.5,15,   15}}
};
FuzzySet tempMFsVent[] = {
  {"Bajo",      trapmf, {  0,   0,  10, 23}},
  {"Deseado",   trimf,  {21.5,28.5,35.5, 0}},
  {"MedioAlto", trimf,  {34,  36.75,39.5,0}},
  {"Alto",      trapmf, {38,   42, 100,100}}
};
FuzzySet ventMFs[] = {
  {"Apagado", trapmf, {  0,   0,   5, 10}},
  {"Bajo",    trimf,  {  0,   20,  40, 0}},
  {"Medio",   trimf,  {30,   50,  70, 0}},
  {"Alto",    trapmf, {60,   75, 100,100}}
};

// ==================== Reglas Difusas ====================
bombaRegla bombaReglas[] = {
  {0,0,0,2},{1,0,0,1},{2,0,0,0},{3,0,0,0},{4,0,0,0},
  {0,1,0,2},{1,1,0,1},{2,1,0,0},{3,1,0,0},{4,1,0,0},
  {0,2,0,2},{1,2,0,1},{2,2,0,0},{3,2,0,0},{4,2,0,0},
  {0,0,1,2},{1,0,1,1},{2,0,1,0},{3,0,1,0},{4,0,1,0},
  {0,1,1,2},{1,1,1,1},{2,1,1,0},{3,1,1,0},{4,1,1,0},
  {0,2,1,2},{1,2,1,1},{2,2,1,0},{3,2,1,0},{4,2,1,0},
  {0,0,2,2},{1,0,2,1},{2,0,2,0},{3,0,2,0},{4,0,2,0},
  {0,1,2,2},{1,1,2,1},{2,1,2,0},{3,1,2,0},{4,1,2,0},
  {0,2,2,2},{1,2,2,1},{2,2,2,0},{3,2,2,0},{4,2,2,0}
};
ventRegla ventReglas[] = {
  {0,0},{1,0},{2,2},{3,3}
};

// ==================== Defuzzificación ====================
float defuzzifyBomba(float suelo_hum, float hum, float temp) {
  const int STEPS = 100;
  float num = 0, den = 0;
  for (int i = 0; i < STEPS; ++i) {
    float x = 15.0f * i / (STEPS - 1);
    float mu_out = 0;
    for (auto &r : bombaReglas) {
      float a = computeMF(suelo_humMFs[r.suelo_hum], suelo_hum);
      float b = computeMF(humMFs[r.hum], hum);
      float c = computeMF(tempMFsBomba[r.temp], temp);
      float alpha = min(a, min(b, c));
      float mf_b = computeMF(bombaMFs[r.bomba], x);
      mu_out = max(mu_out, min(alpha, mf_b));
    }
    num += x * mu_out;
    den += mu_out;
  }
  return den == 0 ? 0 : num / den;
}
float defuzzifyVent(float temp) {
  const int STEPS = 100;
  float num = 0, den = 0;
  for (int i = 0; i < STEPS; ++i) {
    float x = 100.0f * i / (STEPS - 1);
    float mu_out = 0;
    for (auto &r : ventReglas) {
      float alpha = computeMF(tempMFsVent[r.temp], temp);
      float mf_v = computeMF(ventMFs[r.vent], x);
      mu_out = max(mu_out, min(alpha, mf_v));
    }
    num += x * mu_out;
    den += mu_out;
  }
  return den == 0 ? 0 : num / den;
}

// ==================== Callbacks Blynk ====================
BLYNK_WRITE(V11) {
  modoAutomatico = param.asInt();
  Serial.printf("Modo %s\n", modoAutomatico ? "AUTOMÁTICO" : "MANUAL");
}

// V12 – Override instantáneo de la bomba (siempre)
BLYNK_WRITE(V12) {
  bombaManual = param.asInt();
  Serial.printf("Bomba manual %s\n", bombaManual ? "ENCENDIDA" : "APAGADA");
  // Acción inmediata siempre, aunque esté en automático
  digitalWrite(BOMBA_PIN, bombaManual ? HIGH : LOW);
}

// V13 – Override instantáneo del ventilador (siempre)
BLYNK_WRITE(V13) {
  ventiladorManualPWM = param.asInt();
  Serial.printf("PWM ventilador manual: %d\n", ventiladorManualPWM);
  // Acción inmediata siempre, aunque esté en automático
  ledcWrite(pwm_ch, ventiladorManualPWM);
}

BLYNK_WRITE(V14) {
  if (param.asInt()) {
    germStartMillis  = millis();  // Marca inicio de conteo
    lastRiegoMillis  = millis();  // Reinicia tiempo de riego
    lcdPage = 0;                  // (opcional) ir a pantalla 0
    actualizarLCD();
  }
}

BLYNK_WRITE(V9) {
  brillo = param.asInt();
  pixels.setBrightness(brillo);
  // Actualizar color actual
  for (int i = 0; i < NUMPIXELES; i++) {
    switch (color_selec) {
      case 0: pixels.setPixelColor(i, pixels.Color(0, 0, 255)); break;
      case 1: pixels.setPixelColor(i, pixels.Color(0, 255, 0)); break;
      case 2: pixels.setPixelColor(i, pixels.Color(255, 0, 0)); break;
      default: pixels.setPixelColor(i, pixels.Color(0, 0, 255)); break;
    }
  }
  pixels.show();
}

BLYNK_WRITE(V10) {
  color_selec = param.asInt();
  // Actualizar color actual
  for (int i = 0; i < NUMPIXELES; i++) {
    switch (color_selec) {
      case 0: pixels.setPixelColor(i, pixels.Color(0, 0, 255)); break;
      case 1: pixels.setPixelColor(i, pixels.Color(0, 255, 0)); break;
      case 2: pixels.setPixelColor(i, pixels.Color(255, 0, 0)); break;
      default: pixels.setPixelColor(i, pixels.Color(0, 0, 255)); break;
    }
  }
  pixels.show();
}

// ==================== Función de Control Principal ====================
void controlLoop() {
  // --- Humedad de suelo FC-28 ---
  raw = analogRead(FC28_PIN);
  suelo_hum = map(raw, FC28_SECO, FC28_HUM, 0, 100);
  suelo_hum = constrain(suelo_hum, 0, 100);

  // --- DHT11 ---
  float hum  = dht.readHumidity();
  float temp = dht.readTemperature();
  if (isnan(hum) || isnan(temp)) {
    Serial.println("Error leyendo DHT");
    return;
  }

  // --- Nivel de agua ---
  int estado_niv = digitalRead(NIV_PIN);
  const char* nivelTexto = (estado_niv == LOW) ? "Nivel bajo" : "Nivel alto";
  if (estado_niv == LOW && !notificacionNivelEnviada) {
    Blynk.logEvent("nivel_bajo", "Nivel bajo detectado. Rellenar tanque.");
    notificacionNivelEnviada = true;
  } else if (estado_niv == HIGH) {
    notificacionNivelEnviada = false;
  }

  // --- Sensor NPK Modbus ---
  int N = -1, P = -1, K = -1;
  uint8_t res = node.readHoldingRegisters(0x1E, 3);
  if (res == node.ku8MBSuccess) {
    N = node.getResponseBuffer(0);
    P = node.getResponseBuffer(1);
    K = node.getResponseBuffer(2);
  } else {
    Serial.println("Error leyendo NPK");
  }

  // Variables de salida
  float int_bomba = 0;
  float niv_vent   = 0;
  const char* bombaEtiq = "Manual";
  const char* ventEtiq  = "Manual";

  if (modoAutomatico) {
    // --- Lógica difusa ---
    int_bomba = defuzzifyBomba(suelo_hum, hum, temp);
    niv_vent  = defuzzifyVent(temp);

    // PWM escalonado ventilador
    int pwmValor = (niv_vent <= 30) ? 0 : (niv_vent <= 70) ? 160 : 255;
    ledcWrite(pwm_ch, pwmValor);

    // Bomba con retardo bloqueante
    if (int_bomba > 1.5) {
      int dur = (int_bomba <= 6.0)  ? 1500 :
                (int_bomba <= 10.5) ? 3500 : 5000;
      digitalWrite(BOMBA_PIN, HIGH);
      delay(dur);
      digitalWrite(BOMBA_PIN, LOW);
    }

    bombaEtiq = fuzzyLabel(int_bomba, bombaMFs, sizeof(bombaMFs)/sizeof(FuzzySet));
    ventEtiq  = fuzzyLabel(niv_vent,  ventMFs,  sizeof(ventMFs) /sizeof(FuzzySet));

    // Sobreponer manual en auto
    if (bombaManual) {
      Serial.println("💧 Bomba activada manualmente (auto)");
      digitalWrite(BOMBA_PIN, HIGH);
      delay(3000);
      digitalWrite(BOMBA_PIN, LOW);
    }
    if (ventiladorManualPWM > 0) {
      Serial.printf("🌬️ PWM manual en auto: %d\n", ventiladorManualPWM);
      ledcWrite(pwm_ch, ventiladorManualPWM);
    }
  } else {
    // Modo manual directo
    digitalWrite(BOMBA_PIN, bombaManual ? HIGH : LOW);
    ledcWrite(pwm_ch, ventiladorManualPWM);
  }

  // --- Debug / Reporte ---
  Serial.printf(
    "Lecturas:\n"
    "Suelo: %.1f%%  Humedad: %.1f%%  Temp: %.1f°C  Nivel: %s\n"
    "N: %d  P: %d  K: %d\n"
    "Modo: %s  | BombaMan: %s  VentManPWM: %d\n"
    "------------------------------\n",
    suelo_hum, hum, temp, nivelTexto,
    N, P, K,
    modoAutomatico ? bombaEtiq : (bombaManual ? "ON" : "OFF"),
    bombaManual ? "ON" : "OFF",
    ventiladorManualPWM
  );

  // --- Envío a Blynk ---
  if (Blynk.connected()) {
    Blynk.virtualWrite(V0, hum);
    Blynk.virtualWrite(V1, temp);
    Blynk.virtualWrite(V2, suelo_hum);
    Blynk.virtualWrite(V3, N);
    Blynk.virtualWrite(V4, P);
    Blynk.virtualWrite(V5, K);
    Blynk.virtualWrite(V6, nivelTexto);
    Blynk.virtualWrite(V7, int_bomba);
    Blynk.virtualWrite(V8, niv_vent);
  }
}

// ==================== Verificación Wi-Fi/Blynk ====================
void verificarWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi desconectado. Reconectando...");
    WiFi.disconnect();
    delay(100);
    WiFi.begin(red, contrasena);
  } else if (!Blynk.connected()) {
    Serial.println("WiFi OK pero Blynk desconectado. Reconectando Blynk...");
    Blynk.connect();
  }
}

// ==================== RS485 Pre/Post Transmisión ====================
void preTransmission() {
  digitalWrite(RE_DE, HIGH);
  delayMicroseconds(10);
}
void postTransmission() {
  digitalWrite(RE_DE, LOW);
  delayMicroseconds(10);
}

void actualizarLCD() {
  // 1) Día de germinación (1–7)
  int dia = 0;
  if (germStartMillis) {
    unsigned long dias = (millis() - germStartMillis) / 86400000UL + 1;
    if (dias > 7) dias = 7;
    dia = dias;
  }
  // 2) Nivel de tanque
  int estado_niv = digitalRead(NIV_PIN);
  const char* nivelAgua = (estado_niv == LOW) ? "BAJO" : "ALTO";
  // 3) Minutos desde último riego
  unsigned long mins = (millis() - lastRiegoMillis) / 60000UL;

  lcd.clear();
  switch (lcdPage) {
    case 0:
      lcd.setCursor(0,0);
      lcd.print("Germinac. dia ");
      lcd.print(dia);
      break;
    case 1:
      lcd.setCursor(0,0);
      lcd.print("Nivel tanque:");
      lcd.setCursor(0,1);
      lcd.print(nivelAgua);
      break;
    case 2:
      lcd.setCursor(0,0);
      lcd.print("T. ult. riego:");
      lcd.setCursor(0,1);
      lcd.print(mins);
      lcd.print(" min");
      break;
  }
}

// ==================== Setup ====================
void setup() {
  Serial.begin(115200);

  // FC-28
  // Configuro ADC en 12 bits y atenuación para todo el rango 0–3.3 V
  analogReadResolution(12);       // 0..4095
  analogSetAttenuation(ADC_11db); // para medir hasta ~3.3 V
  // RS485 NPK
  Serial2.begin(9600, SERIAL_8N1, RXD2, TXD2);
  pinMode(RE_DE, OUTPUT);
  digitalWrite(RE_DE, LOW);
  delay(2000);
  node.begin(1, Serial2);
  node.preTransmission(preTransmission);
  node.postTransmission(postTransmission);

  // Wi-Fi & Blynk
  WiFi.begin(red, contrasena);
  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
  }
  Serial.println("\nWiFi conectado");
  Blynk.config(BLYNK_AUTH_TOKEN);
  Blynk.connect();
  Blynk.syncVirtual(V11, V12, V13, V9, V10, V14);

  // Sensores y actuadores
  dht.begin();
  pinMode(BOMBA_PIN, OUTPUT);
  pinMode(NIV_PIN, INPUT_PULLUP);
  digitalWrite(BOMBA_PIN, LOW);

  // PWM ventilador
  ledcWrite(pwm_ch, ventiladorManualPWM);
  ledcWrite(pwm_ch, 0);

  // NeoPixel
  pixels.begin();
  pixels.setBrightness(brillo);
  // color inicial
  for (int i = 0; i < NUMPIXELES; i++) {
    pixels.setPixelColor(i, pixels.Color(0, 0, 255));
  }
  pixels.show();

  // ----- LCD I2C -----
  Wire.begin(21, 22);    // SDA=21, SCL=22 (ajusta si tu placa usa otros pines)
  lcd.begin(16, 2);      // 16 caracteres × 2 líneas
  lcd.setBacklight(HIGH);

  // Timers
  timer.setInterval(30000L, controlLoop);
  timer.setInterval(15000L, verificarWiFi);
  // Rotar pantalla cada 3 s
  timer.setInterval(PAGE_INTERVAL, []() {
    lcdPage = (lcdPage + 1) % 3;
    actualizarLCD();
  });
  actualizarLCD();

}

// ==================== Loop ====================
void loop() {
  if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
    if (estabaDesconectado) {
      Serial.println("Reconexión detectada. Enviando evento...");
      Blynk.logEvent("conexion_restaurada", "WiFi/Blynk restablecido");
      estabaDesconectado = false;
    }
    Blynk.run();
  } else {
    if (!estabaDesconectado) {
      Serial.println("Conexión perdida. Esperando reconexión...");
      estabaDesconectado = true;
    }
  }
  timer.run();
}