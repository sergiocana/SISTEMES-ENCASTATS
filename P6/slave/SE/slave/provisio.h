#pragma once
// Credencials WiFi per BLE, desades a NVS. El BLE només serveix per a això: un cop configurat, s'apaga.
#include <WiFi.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#if ESP_ARDUINO_VERSION_MAJOR < 3
#include <BLE2902.h>
#endif

#define UUID_SERVEI "eaaffcbe-8038-4ff9-9a46-5f6817a91637"
#define UUID_CRED   "2b461a99-8415-41d9-bf48-d017397a587d"
#define UUID_ESTAT  "0593c17a-bf21-4bed-be6c-1ab4024c6c7e"

namespace provisio {
String rebut;
volatile bool nou = false;
BLECharacteristic* estat = nullptr;

struct CredCb : BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    rebut += c->getValue().c_str();
    nou = true;
  }
};

inline void avisa(const char* t) {
  Serial.printf("[BLE] %s\n", t);
  estat->setValue((uint8_t*)t, strlen(t));
  estat->notify();
}
}

inline bool llegeixCredencials(String& ssid, String& clau) {
  Preferences p;
  p.begin("wifi", true);
  ssid = p.getString("ssid", "");
  clau = p.getString("clau", "");
  p.end();
  return ssid.length();
}

inline void esborraCredencials() {
  Preferences p;
  p.begin("wifi", false);
  p.clear();
  p.end();
  ESP.restart();
}

// Reintenta: després d'un reinici l'AP pot refusar la primera associació (sessió antiga encara oberta)
inline bool connectaWifi(const String& ssid, const String& clau, uint32_t ms = 20000) {
  WiFi.mode(WIFI_STA);
  for (uint32_t t0 = millis(); millis() - t0 < ms;) {
    WiFi.begin(ssid.c_str(), clau.c_str());
    for (uint32_t t1 = millis(); millis() - t1 < 4000; delay(50))
      if (WiFi.status() == WL_CONNECTED) return true;
    WiFi.disconnect();
  }
  return false;
}

// Espera {"ssid":"...","clau":"..."} per BLE, prova la xarxa, la desa i apaga el BLE.
// No torna: reinicia amb les credencials desades.
inline void demanaCredencials(const char* nomBle) {
  BLEDevice::init(nomBle);
  BLEDevice::setMTU(247);
  BLEService* sv = BLEDevice::createServer()->createService(UUID_SERVEI);
  sv->createCharacteristic(UUID_CRED, BLECharacteristic::PROPERTY_WRITE)->setCallbacks(new provisio::CredCb());
  provisio::estat = sv->createCharacteristic(UUID_ESTAT, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
#if ESP_ARDUINO_VERSION_MAJOR < 3
  provisio::estat->addDescriptor(new BLE2902());
#endif
  sv->start();
  BLEDevice::getAdvertising()->addServiceUUID(UUID_SERVEI);
  BLEDevice::startAdvertising();
  provisio::avisa("SENSE CREDENCIALS");

  for (;;) {
    delay(50);
    if (!provisio::nou) continue;
    JsonDocument d;
    DeserializationError err = deserializeJson(d, provisio::rebut);
    if (err == DeserializationError::IncompleteInput) continue;  // l'escriptura pot arribar trossejada
    provisio::nou = false;
    provisio::rebut = "";
    if (err || !d["ssid"].is<const char*>() || !d["clau"].is<const char*>()) {
      provisio::avisa("JSON INVALID");
      continue;
    }
    String ssid = d["ssid"].as<String>(), clau = d["clau"].as<String>();
    provisio::avisa("CONNECTANT");
    if (!connectaWifi(ssid, clau)) {
      WiFi.disconnect(true);
      provisio::avisa("WIFI KO");
      continue;
    }
    Preferences p;
    p.begin("wifi", false);
    p.putString("ssid", ssid);
    p.putString("clau", clau);
    p.end();
    provisio::avisa("OK");
    delay(500);
    ESP.restart();  // BLEDevice::deinit(true) corromp el heap al core 3.x: arrenquem net amb les credencials
  }
}
