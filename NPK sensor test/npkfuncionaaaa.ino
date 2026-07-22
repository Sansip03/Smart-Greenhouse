#include <ModbusMaster.h>

// Pines RS485
#define RXD2 16
#define TXD2 17
#define RE_DE 4

ModbusMaster node;

void preTransmission() {
  digitalWrite(RE_DE, HIGH);
  delayMicroseconds(10);
}

void postTransmission() {
  digitalWrite(RE_DE, LOW);
  delayMicroseconds(10);
}

void setup() {
  Serial.begin(115200);
  Serial.println("📡 Iniciando lectura del sensor SEN0605 (NPK)...");

  Serial2.begin(9600, SERIAL_8N1, RXD2, TXD2);
  pinMode(RE_DE, OUTPUT);
  digitalWrite(RE_DE, LOW);

  delay(2000); // Deja que el sensor se estabilice

  node.begin(1, Serial2);  // Dirección del sensor (confirmada)
  node.preTransmission(preTransmission);
  node.postTransmission(postTransmission);
}

void loop() {
  // Leer solo registros de NPK: 0x1E (30), 0x1F (31), 0x20 (32)
  uint8_t result = node.readHoldingRegisters(0x1E, 3);

  if (result == node.ku8MBSuccess) {
    int N = node.getResponseBuffer(0);
    int P = node.getResponseBuffer(1);
    int K = node.getResponseBuffer(2);

    Serial.println("🧪 Lecturas NPK:");
    Serial.printf("🌱 Nitrógeno   : %d mg/kg\n", N);
    Serial.printf("🌱 Fósforo     : %d mg/kg\n", P);
    Serial.printf("🌱 Potasio     : %d mg/kg\n", K);
    Serial.println("-----------------------------");
  } else {
    Serial.printf("❌ Error Modbus al leer NPK: Código 0x%02X\n", result);
  }

  delay(4000); // Espera antes de siguiente lectura
}
