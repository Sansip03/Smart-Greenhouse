#define BLYNK_TEMPLATE_ID "TMPL3ulfJvoST"
#define BLYNK_TEMPLATE_NAME "NPK"
char auth[] = "qSN59_mWJTO4rMkiRkgqbJxcX7VqsfwH";

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>

#define BLYNK_PRINT Serial


// Your WiFi credentials.
// Set password to "" for open networks.
char ssid[] = "ALSELECTRO";///Enter your wifi name
char pass[] = "**********";// Enter wifi password

// Define UART pins
#define TX_PIN 17
#define RX_PIN 16

BlynkTimer timer;

void sendModbusQuery(uint8_t *query, size_t size) {
  Serial2.write(query, size);
}

void readModbusResponse() {
  while(Serial2.available() > 0) {
    uint8_t response[20]; // Adjust size accordingly
    size_t length = Serial2.readBytes(response, sizeof(response));
    
    if (length >= 9) {
      // Parse response
      uint16_t n_value = (response[3] << 8) | response[4];
      uint16_t p_value = (response[5] << 8) | response[6];
      uint16_t k_value = (response[7] << 8) | response[8];

      // Send NPK values to Blynk virtual pins
      Blynk.virtualWrite(V1, n_value);
      Blynk.virtualWrite(V2, p_value);
      Blynk.virtualWrite(V3, k_value);
    } else {
      Serial.println("Failed to read NPK values.");
    }
  }
}

void sendSensor() {
  // Define the fixed Modbus query
  uint8_t customQuery[] = {0x01, 0x03, 0x00, 0x1E, 0x00, 0x03, 0x65, 0xCD};
  sendModbusQuery(customQuery, sizeof(customQuery));
}

void setup() {
  // Initialize UART
  Serial.begin(9600);
  Serial2.begin(9600, SERIAL_8N1, RX_PIN, TX_PIN);

  // Initialize Blynk
  Blynk.begin(auth, ssid, pass);

  // Setup a function to be called every second
  timer.setInterval(1000L, sendSensor);
}

void loop() {
  Blynk.run();
  timer.run();
  readModbusResponse();
  delay(100);  // Adjust as needed
}
