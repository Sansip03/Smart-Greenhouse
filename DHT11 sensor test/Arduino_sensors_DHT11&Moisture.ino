/*#include <PubSubClient.h>
#include <Wire.h>  
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiServer.h>
#include <WiFiUdp.h>*/ 

#include <DHT.h>
DHT dht(4,DHT11);

/*#define wifi_ssid "Totalplay-79B0"
#define wifi_password "79B0FF24KHm99hfD"
#define mqtt_server "192.168.100.10"

#define temperature_celsius_topic "sensor/DH11/temperature"
#define humidity_enviroment_topic "sensor/DH11/humidity"
#define moisture_topic "sensor/DFrobot/moisture/"

WiFiClient espClient;
PubSubClient client(espClient);*/

void setup() {
  Serial.begin(115200);
  
  /*Setup_wifi();
  client.setServer(mqtt_server,1883);*/
  
  dht.begin(); 
}

void loop() {
  if(!client.connected()) {
    reconnect();
  }
  client.loop();

  delay(3000);

  float hum=dht.readHumidity();
  float temp=dht.readTemperature();
  int humSoil=analogRead(14);

  if(isnan(hum) || isnan(temp) || isnan(humSoil)){
    Serial.println("Failed to read sensors");
    return;
  }
  
  Serial.print("Humidity: ");
  Serial.print(hum);
  Serial.println("%\t");
  Serial.print("Temperature: ");  
  Serial.print(temp);  
  Serial.print("°C\t");  

  if (humSoil>=1000){
    Serial.println("Not in soil");
  }
  else if (humSoil<1000 && humSoil>=600){
    Serial.println("dry");
  }
  else if (humSoil<600 && humSoil>=370){
    Serial.println("moisture");
  }
  else if (humSoil<370){
    Serial.println("overmoisture");
  } 

  Serial.print("Temperature in Celcius:");
  Serial.print(String(temp).c_str());
  Serial.print(temperature_celsius_topic, String(temp).c_str(), true);

  Serial.print("Air humidity in %:");
  Serial.print(String(hum).c_str());
  Serial.print(humidity_enviroment_topic, String(hum).c_str(), true);

  Serial.print("Soil moisture in states:");
  Serial.print(String(humSoil).c_str());
  Serial.print(moisture_topic, String(humSoil).c_str(), true);
}
