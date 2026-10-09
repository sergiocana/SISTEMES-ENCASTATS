#include <DHT.h>

#define DHTPIN 7
#define DHTTYPE DHT22

DHT dht(DHTPIN, DHTTYPE);

void setup() {
  Serial.begin(115200);
  dht.begin();

  Serial.println("Prueba DHT22 cada 500 ms");
}

void loop() {
  float humedad = dht.readHumidity();
  float temperatura = dht.readTemperature();

  if (isnan(humedad) || isnan(temperatura)) {
    Serial.println("Lectura fallida");
  } else {
    Serial.print("Temperatura: ");
    Serial.print(temperatura);
    Serial.print(" C | Humedad: ");
    Serial.print(humedad);
    Serial.println(" %");
  }

  delay(500);
}