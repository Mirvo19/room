#include <Bonezegei_DHT11.h>

#define DHTPIN A0
Bonezegei_DHT11 dht(DHTPIN);

void setup() {
  Serial.begin(9600);
  dht.begin();
}

void loop() {
  dht.getData();
  float temp = dht.getTemperature();
  int hum = dht.getHumidity();

  // Python expects EXACTLY: "Temperature,Humidity"
  Serial.print(temp);
  Serial.print(",");
  Serial.println(hum);

  delay(2000);
}