// Define the Serial port to communicate with ESP32
#define SerialPort Serial2  

// Define the queries to send to the NPK sensor
uint8_t npkQuery[] = {0x01, 0x03, 0x00, 0x1E, 0x00, 0x03, 0x65, 0xCD};


void setup() {
  Serial.begin(9600);
  SerialPort.begin(9600, SERIAL_8N1, 16, 17); // Change the pins according to your ESP32's hardware serial pins
}


void loop() {
  // Send query to the NPK sensor
  SerialPort.write(npkQuery, sizeof(npkQuery));

  // Wait for response from the sensor
  delay(100); // Adjust delay as needed

  // Check if there's data available to read
  if (SerialPort.available() >= 11) { // Adjust the number based on the expected response length
    // Read the response
    uint8_t npkResponse[11]; // Adjust the size based on the expected response length
    SerialPort.readBytes(npkResponse, sizeof(npkResponse));

    // Extract N, P, and K values from the received response
    uint16_t nitrogen = (npkResponse[3] << 8) | npkResponse[4];
    uint16_t phosphorus = (npkResponse[5] << 8) | npkResponse[6];
    uint16_t potassium = (npkResponse[7] << 8) | npkResponse[8];

    // Print the values
    Serial.println("NPK Values:");
    Serial.print("Nitrogen: ");
    Serial.println(nitrogen);
    Serial.print("Phosphorus: ");
    Serial.println(phosphorus);
    Serial.print("Potassium: ");
    Serial.println(potassium);
  }
  delay(500);
}


