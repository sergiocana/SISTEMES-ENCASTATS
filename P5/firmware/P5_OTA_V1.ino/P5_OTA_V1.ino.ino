
#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <time.h>
#include <math.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <M5Unified.h>
#include <DHT.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>

// ==================================================
// P5 - ACTUALIZACION OTA
// ==================================================

const char* FIRMWARE_VERSION = "1.0.0";

const char* OTA_URL =
    "http://172.20.10.4:8000/firmware_v2.bin";

const char* TOPIC_CMD_OTA =
    "uvic/se2627/sergiocana/node01/cmd/ota";

const char* TOPIC_VERSION =
    "uvic/se2627/sergiocana/node01/firmware/version";

const char* TOPIC_OTA_STATUS =
    "uvic/se2627/sergiocana/node01/firmware/ota_status";

bool otaPending = false;

// ==================================================
// SENSOR
// ==================================================

#define DHTPIN 7
#define DHTTYPE DHT22

DHT dht(DHTPIN, DHTTYPE);

float currentTemperature = NAN;
float currentHumidity = NAN;
float lastTemperatureSent = NAN;

bool dhtError = true;

unsigned long lastDHTRead = 0;
const unsigned long DHT_INTERVAL = 2000;

// ==================================================
// MQTT
// ==================================================

const char* MQTT_HOST = "172.20.10.4";
const uint16_t MQTT_PORT = 1883;

const char* MQTT_USER = "node01";
const char* MQTT_PASSWORD = "12345uvic";

const char* TOPIC_TEMP =
  "uvic/se2627/sergiocana/node01/telemetria/temp";

const char* TOPIC_HUM =
  "uvic/se2627/sergiocana/node01/telemetria/hum";

const char* TOPIC_STATUS =
  "uvic/se2627/sergiocana/node01/status";

const char* TOPIC_CONFIG_ALL =
  "uvic/se2627/sergiocana/node01/config/#";

const char* TOPIC_CONFIG_PERIODE =
  "uvic/se2627/sergiocana/node01/config/periode";

const char* TOPIC_ACK_PERIODE =
  "uvic/se2627/sergiocana/node01/ack/periode";

const char* TOPIC_CMD_TRANSMISSIO =
  "uvic/se2627/sergiocana/node01/cmd/transmissio";

const char* TOPIC_TRANSMISSIO =
  "uvic/se2627/sergiocana/node01/transmissio";

const char* TOPIC_ALARMA_TEMP =
  "uvic/se2627/sergiocana/node01/alarma/temp";

const char* TOPIC_ALARMA_HUM =
  "uvic/se2627/sergiocana/node01/alarma/hum";

WiFiClient mqttTransport;
PubSubClient mqttClient(mqttTransport);

String mqttClientId;

unsigned long lastMqttAttempt = 0;
unsigned long lastTelemetry = 0;

const unsigned long MQTT_RETRY_INTERVAL = 5000;
unsigned long TELEMETRY_INTERVAL = 10000;

bool mqttAttempted = false;
bool mqttWasConnected = false;
bool transmissionRunning = true;

// ==================================================
// UMBRALES Y ALARMAS
// ==================================================

float tempMin = 10.0f;
float tempMax = 35.0f;

float humMin = 20.0f;
float humMax = 80.0f;

bool alarmTemp = false;
bool alarmHum = false;
bool alarmsInitialized = false;

bool alarmTempDirty = false;
bool alarmHumDirty = false;

unsigned long lastAlarmPublishAttempt = 0;

// ==================================================
// BLE
// ==================================================

#define SERVICE_UUID \
  "7c81c3d4-8a11-4f42-9c31-91c7b4d9f001"

#define CREDENTIALS_UUID \
  "7c81c3d4-8a11-4f42-9c31-91c7b4d9f002"

#define STATE_UUID \
  "7c81c3d4-8a11-4f42-9c31-91c7b4d9f003"

#define TEMPERATURE_UUID \
  "7c81c3d4-8a11-4f42-9c31-91c7b4d9f004"

BLECharacteristic* pCredentials = nullptr;
BLECharacteristic* pState = nullptr;
BLECharacteristic* pTemperature = nullptr;

bool deviceConnected = false;

portMUX_TYPE credentialsMux = portMUX_INITIALIZER_UNLOCKED;

char pendingSSID[33] = {};
char pendingPassword[65] = {};

bool credentialsPending = false;
bool invalidCredentialsPending = false;

// ==================================================
// WI-FI Y NVS
// ==================================================

Preferences preferences;

String wifiSSID;
String wifiPassword;

bool wifiStarted = false;
bool wifiWasConnected = false;

unsigned long lastWifiAttempt = 0;
const unsigned long WIFI_RETRY_INTERVAL = 10000;

// ==================================================
// BOTON
// ==================================================

unsigned long buttonStart = 0;

bool buttonPressed = false;
bool resetFeedback = false;

// ==================================================
// DECLARACIONES
// ==================================================

void showScreen();
void evaluateAlarms();
void flushAlarmStates();
void mqttCallback(char* topic, byte* payload, unsigned int length);
void checkOTA();

// ==================================================
// PANTALLA
// ==================================================

void showScreen() {
  bool alarmActive =
    alarmsInitialized && (alarmTemp || alarmHum);

  uint16_t background = TFT_BLACK;

  if (dhtError) {
    background = TFT_ORANGE;
  } else if (alarmActive) {
    background = TFT_RED;
  }

  M5.Display.fillScreen(background);
  M5.Display.setTextColor(TFT_WHITE, background);
  M5.Display.setCursor(2, 2);

  M5.Display.println(
    dhtError ? "ERROR SENSOR" :
    alarmActive ? "ALERTA!" : "P3 MQTT"
  );

  M5.Display.printf(
    "WiFi:%s MQTT:%s\n",
    WiFi.status() == WL_CONNECTED ? "OK" : "--",
    mqttClient.connected() ? "OK" : "--"
  );

  if (dhtError) {
    M5.Display.println("DHT22: sense lectura");
  } else {
    M5.Display.printf(
      "T:%.1f C %s\n",
      currentTemperature,
      alarmTemp ? "ALERTA" : "OK"
    );

    M5.Display.printf(
      "H:%.1f %% %s\n",
      currentHumidity,
      alarmHum ? "ALERTA" : "OK"
    );
  }

  M5.Display.printf("T:[%.0f,%.0f] C\n", tempMin, tempMax);
  M5.Display.printf("H:[%.0f,%.0f] %%\n", humMin, humMax);

  M5.Display.printf(
    "Periode:%lu s\n",
    TELEMETRY_INTERVAL / 1000UL
  );

  M5.Display.println(
    transmissionRunning ? "TX:running" : "TX:paused"
  );
}

void setState(const String& state) {
  Serial.print("Estat: ");
  Serial.println(state);

  if (pState != nullptr) {
    pState->setValue(state.c_str());

    if (deviceConnected) {
      pState->notify();
    }
  }

  if (!resetFeedback) {
    showScreen();
  }
}

// ==================================================
// FECHA UTC PARA JSON
// ==================================================

void addTimestamp(JsonDocument& doc) {
  time_t now = time(nullptr);

  if (now < 1700000000) {
    doc["ts"] = nullptr;
    return;
  }

  struct tm utc;
  gmtime_r(&now, &utc);

  char timestamp[25];

  strftime(
    timestamp,
    sizeof(timestamp),
    "%Y-%m-%dT%H:%M:%SZ",
    &utc
  );

  doc["ts"] = timestamp;
}

// ==================================================
// CREDENCIALES
// ==================================================

void saveCredentials() {
  preferences.begin("wifi", false);

  preferences.putString("ssid", wifiSSID);
  preferences.putString("password", wifiPassword);

  preferences.end();

  Serial.println("Credencials WiFi guardades a NVS");
}

bool loadCredentials() {
  preferences.begin("wifi", true);

  wifiSSID = preferences.getString("ssid", "");
  wifiPassword = preferences.getString("password", "");

  preferences.end();

  return wifiSSID.length() > 0;
}

void startWiFi() {
  if (mqttClient.connected()) {
    mqttClient.publish(TOPIC_STATUS, "offline", true);
    mqttClient.disconnect();
  }

  mqttTransport.stop();

  wifiWasConnected = false;
  mqttWasConnected = false;
  mqttAttempted = false;

  WiFi.disconnect();
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);

  Serial.print("Connectant a WiFi: ");
  Serial.println(wifiSSID);

  WiFi.begin(wifiSSID.c_str(), wifiPassword.c_str());

  wifiStarted = true;
  lastWifiAttempt = millis();

  setState("CONNECTANT");
}

void processCredentials() {
  char ssid[33] = {};
  char password[65] = {};

  bool received = false;
  bool invalid = false;

  portENTER_CRITICAL(&credentialsMux);

  invalid = invalidCredentialsPending;
  invalidCredentialsPending = false;

  if (credentialsPending) {
    memcpy(ssid, pendingSSID, sizeof(ssid));
    memcpy(password, pendingPassword, sizeof(password));

    credentialsPending = false;
    received = true;
  }

  portEXIT_CRITICAL(&credentialsMux);

  if (invalid) {
    setState("JSON INVALID");
  }

  if (received) {
    wifiSSID = ssid;
    wifiPassword = password;
    startWiFi();
  }
}

// ==================================================
// RECONEXION WI-FI
// ==================================================

void checkWiFiConnection() {
  if (!wifiStarted) {
    return;
  }

  bool connected = WiFi.status() == WL_CONNECTED;

  if (connected && !wifiWasConnected) {
    wifiWasConnected = true;

    saveCredentials();

    Serial.print("IP ESP32: ");
    Serial.println(WiFi.localIP());

    configTime(0, 0, "pool.ntp.org", "time.nist.gov");

    mqttAttempted = false;
    setState("OPERATIU");
  }

  if (!connected && wifiWasConnected) {
    wifiWasConnected = false;
    mqttWasConnected = false;

    mqttTransport.stop();

    setState("STANDBY");
  }

  if (!connected &&
      millis() - lastWifiAttempt >= WIFI_RETRY_INTERVAL) {
    lastWifiAttempt = millis();

    Serial.println("Reintentant WiFi...");
    WiFi.reconnect();
  }
}

// ==================================================
// ESTADO DE TRANSMISION
// ==================================================

void publishTransmissionState() {
  const char* state =
    transmissionRunning ? "running" : "paused";

  if (!mqttClient.publish(TOPIC_TRANSMISSIO, state, true)) {
    Serial.println("Error publicant estat de transmissio");
  }
}

// ==================================================
// CONEXION MQTT
// ==================================================

void checkMQTTConnection() {
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }

  if (mqttClient.connected()) {
    mqttClient.loop();

    if (mqttClient.connected()) {
      return;
    }
  }

  if (mqttWasConnected) {
    mqttWasConnected = false;
    setState("MQTT DESCONECTAT");
  }

  if (mqttAttempted &&
      millis() - lastMqttAttempt < MQTT_RETRY_INTERVAL) {
    return;
  }

  mqttAttempted = true;

  Serial.print("Connectant a MQTT: ");
  Serial.println(MQTT_HOST);

  bool connected = mqttClient.connect(
    mqttClientId.c_str(),
    MQTT_USER,
    MQTT_PASSWORD,
    TOPIC_STATUS,
    1,
    true,
    "offline"
  );

  lastMqttAttempt = millis();

  if (!connected) {
    Serial.print("Error MQTT: ");
    Serial.println(mqttClient.state());
    return;
  }

  mqttWasConnected = true;

  if (!mqttClient.subscribe(TOPIC_CMD_TRANSMISSIO, 1)) {
    Serial.println("Error subscrivint ordres");
  }

  if (!mqttClient.subscribe(TOPIC_CONFIG_ALL, 1)) {
    Serial.println("Error subscrivint configuracio");
  }

  // NUEVO: suscripcion para recibir la orden OTA
  if (!mqttClient.subscribe(TOPIC_CMD_OTA, 1)) {
    Serial.println("Error subscrivint OTA");
  }

  mqttClient.publish(TOPIC_VERSION, FIRMWARE_VERSION, true);

  publishTransmissionState();

  bool sent = mqttClient.publish(
    TOPIC_STATUS,
    "online",
    true
  );

  Serial.println(
    sent ? "Estat online publicat" : "Error publicant estat"
  );

  if (alarmsInitialized) {
    alarmTempDirty = true;
    alarmHumDirty = true;
  }

  lastTelemetry = millis();

  setState("MQTT CONNECTAT");
}

// ==================================================
// ALARMAS
// ==================================================

bool publishAlarm(
  const char* topic,
  const char* magnitude,
  bool active,
  float value,
  float minimum,
  float maximum
) {
  JsonDocument doc;

  doc["magnitud"] = magnitude;
  doc["activa"] = active;
  doc["estat"] = active ? "alarma" : "normal";
  doc["valor"] = roundf(value * 10.0f) / 10.0f;
  doc["min"] = minimum;
  doc["max"] = maximum;
  doc["uptime_ms"] = millis();

  addTimestamp(doc);

  String json;
  serializeJson(doc, json);

  bool sent = mqttClient.publish(topic, json.c_str(), true);

  if (sent) {
    Serial.print("Estat alarma publicat: ");
    Serial.print(topic);
    Serial.print(" -> ");
    Serial.println(json);
  }

  return sent;
}

void flushAlarmStates() {
  if (!mqttClient.connected() ||
      !alarmsInitialized ||
      dhtError) {
    return;
  }

  if (millis() - lastAlarmPublishAttempt < 250) {
    return;
  }

  lastAlarmPublishAttempt = millis();

  if (alarmTempDirty) {
    if (publishAlarm(
          TOPIC_ALARMA_TEMP,
          "temp",
          alarmTemp,
          currentTemperature,
          tempMin,
          tempMax)) {
      alarmTempDirty = false;
    }
  }

  if (alarmHumDirty) {
    if (publishAlarm(
          TOPIC_ALARMA_HUM,
          "hum",
          alarmHum,
          currentHumidity,
          humMin,
          humMax)) {
      alarmHumDirty = false;
    }
  }
}

void evaluateAlarms() {
  if (dhtError ||
      isnan(currentTemperature) ||
      isnan(currentHumidity)) {
    return;
  }

  bool newTempAlarm =
    currentTemperature < tempMin ||
    currentTemperature > tempMax;

  bool newHumAlarm =
    currentHumidity < humMin ||
    currentHumidity > humMax;

  bool tempChanged =
    !alarmsInitialized || newTempAlarm != alarmTemp;

  bool humChanged =
    !alarmsInitialized || newHumAlarm != alarmHum;

  alarmTemp = newTempAlarm;
  alarmHum = newHumAlarm;
  alarmsInitialized = true;

  if (tempChanged) {
    alarmTempDirty = true;

    Serial.printf(
      "[%lu ms] Alarma temperatura: %s; valor=%.1f\n",
      millis(),
      alarmTemp ? "INICI" : "NORMAL / FI",
      currentTemperature
    );
  }

  if (humChanged) {
    alarmHumDirty = true;

    Serial.printf(
      "[%lu ms] Alarma humitat: %s; valor=%.1f\n",
      millis(),
      alarmHum ? "INICI" : "NORMAL / FI",
      currentHumidity
    );
  }
}

// ==================================================
// LECTURA DHT22 Y NOTIFICACION BLE
// ==================================================

void updateSensor() {
  if (millis() - lastDHTRead < DHT_INTERVAL) {
    return;
  }

  lastDHTRead = millis();

  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  if (isnan(temperature) || isnan(humidity)) {
    dhtError = true;
    Serial.println("Error llegint DHT22");

    if (!resetFeedback) {
      showScreen();
    }

    return;
  }

  dhtError = false;

  currentTemperature = temperature;
  currentHumidity = humidity;

  String text = String(temperature, 1);
  pTemperature->setValue(text.c_str());

  if (deviceConnected &&
      (isnan(lastTemperatureSent) ||
       fabsf(temperature - lastTemperatureSent) >= 0.1f)) {
    pTemperature->notify();
    lastTemperatureSent = temperature;
  }

  Serial.printf(
    "[%lu ms] Temperatura: %.1f C | Humitat: %.1f %%\n",
    millis(),
    temperature,
    humidity
  );

  evaluateAlarms();

  if (!resetFeedback) {
    showScreen();
  }

  flushAlarmStates();
}

// ==================================================
// TELEMETRIA
// ==================================================

bool publishMeasurement(
  const char* topic,
  float value,
  const char* unit
) {
  JsonDocument doc;

  doc["valor"] = roundf(value * 10.0f) / 10.0f;
  doc["unitat"] = unit;

  addTimestamp(doc);

  String json;
  serializeJson(doc, json);

  bool sent = mqttClient.publish(
    topic,
    json.c_str(),
    false
  );

  Serial.print(sent ? "MQTT enviat: " : "Error MQTT: ");
  Serial.print(topic);
  Serial.print(" -> ");
  Serial.println(json);

  return sent;
}

void sendTelemetry() {
  if (!transmissionRunning || !mqttClient.connected()) {
    return;
  }

  if (millis() - lastTelemetry < TELEMETRY_INTERVAL) {
    return;
  }

  lastTelemetry = millis();

  if (dhtError ||
      isnan(currentTemperature) ||
      isnan(currentHumidity)) {
    Serial.println("Telemetria omesa: lectura DHT22 invalida");
    return;
  }

  publishMeasurement(TOPIC_TEMP, currentTemperature, "°C");
  publishMeasurement(TOPIC_HUM, currentHumidity, "%");
}

// ==================================================
// RESET DE FABRICA
// ==================================================

void factoryReset() {
  if (mqttClient.connected()) {
    mqttClient.publish(TOPIC_STATUS, "offline", true);
    mqttClient.disconnect();
  }

  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
  M5.Display.setCursor(3, 10);
  M5.Display.println("ESBORRANT WIFI...");

  preferences.begin("wifi", false);
  preferences.clear();
  preferences.end();

  delay(500);
  ESP.restart();
}

void checkFactoryResetButton() {
  M5.update();

  if (M5.BtnA.wasPressed()) {
    buttonStart = millis();
    buttonPressed = true;
    resetFeedback = false;
  }

  if (buttonPressed && M5.BtnA.isPressed()) {
    unsigned long held = millis() - buttonStart;

    if (held >= 3000 && !resetFeedback) {
      resetFeedback = true;

      M5.Display.fillScreen(TFT_BLACK);
      M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
      M5.Display.setCursor(3, 10);
      M5.Display.println("RESET?");
      M5.Display.println("Manteniu fins a 5 s");
    }

    if (held >= 5000) {
      factoryReset();
    }
  }

  if (buttonPressed && M5.BtnA.wasReleased()) {
    buttonPressed = false;
    resetFeedback = false;
    showScreen();
  }
}

// ==================================================
// CALLBACKS BLE
// ==================================================

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* server) override {
    deviceConnected = true;
    lastTemperatureSent = NAN;

    Serial.println("Mobil connectat per BLE");
  }

  void onDisconnect(BLEServer* server) override {
    deviceConnected = false;

    Serial.println("Mobil desconnectat de BLE");
    BLEDevice::startAdvertising();
  }
};

class CredentialsCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* characteristic) override {
    String value = characteristic->getValue();

    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, value);

    bool valid = !error;

    if (valid) {
      valid =
        doc["ssid"].is<const char*>() &&
        doc["password"].is<const char*>();
    }

    String ssid;
    String password;

    if (valid) {
      ssid = doc["ssid"].as<String>();
      password = doc["password"].as<String>();

      valid =
        ssid.length() > 0 &&
        ssid.length() <= 32 &&
        password.length() <= 64;
    }

    portENTER_CRITICAL(&credentialsMux);

    if (valid) {
      memcpy(pendingSSID, ssid.c_str(), ssid.length() + 1);

      memcpy(
        pendingPassword,
        password.c_str(),
        password.length() + 1
      );

      credentialsPending = true;
    } else {
      invalidCredentialsPending = true;
    }

    portEXIT_CRITICAL(&credentialsMux);
  }
};

// ==================================================
// INICIAR BLE
// ==================================================

void setupBLE() {
  BLEDevice::init("P3-ESP32");

  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());

  BLEService* service = server->createService(SERVICE_UUID);

  pCredentials = service->createCharacteristic(
    CREDENTIALS_UUID,
    BLECharacteristic::PROPERTY_WRITE
  );

  pCredentials->setCallbacks(new CredentialsCallbacks());

  pState = service->createCharacteristic(
    STATE_UUID,
    BLECharacteristic::PROPERTY_READ |
    BLECharacteristic::PROPERTY_NOTIFY
  );

  pState->addDescriptor(new BLE2902());
  pState->setValue("SENSE CREDENCIALS");

  pTemperature = service->createCharacteristic(
    TEMPERATURE_UUID,
    BLECharacteristic::PROPERTY_READ |
    BLECharacteristic::PROPERTY_NOTIFY
  );

  pTemperature->addDescriptor(new BLE2902());
  pTemperature->setValue("--");

  service->start();

  BLEAdvertising* advertising = BLEDevice::getAdvertising();

  pCredentials->setCallbacks(new CredentialsCallbacks());

  BLEAdvertising* advertising2 = BLEDevice::getAdvertising();
  advertising2->addServiceUUID(SERVICE_UUID);
  advertising2->setScanResponse(true);

  BLEDevice::startAdvertising();

  Serial.println("BLE actiu: P3-ESP32");
}

// ==================================================
// CONFIRMACION DE CONFIGURACION
// ==================================================

void publishConfigAck(
  const String& id,
  const String& parameter,
  float value,
  bool applied,
  const char* reason
) {
  JsonDocument ack;

  ack["id"] = id;
  ack["parametre"] = parameter;
  ack["valor"] = value;
  ack["estat"] = applied ? "aplicat" : "rebutjat";

  if (!applied) {
    ack["motiu"] = reason;
  }

  String topic =
    "uvic/se2627/sergiocana/node01/ack/" + parameter;

  String json;
  serializeJson(ack, json);

  if (!mqttClient.publish(topic.c_str(), json.c_str(), false)) {
    Serial.println("Error publicant acusament");
  }
}

// ==================================================
// CALLBACK MQTT
// ==================================================

void mqttCallback(
  char* topic,
  byte* payload,
  unsigned int length
) {
  String receivedTopic = topic;

  // ----------------------------------------------
  // OTA: comando desde Node-RED
  // ----------------------------------------------

  if (receivedTopic == TOPIC_CMD_OTA) {
    String destino;
    destino.reserve(length);

    for (unsigned int i = 0; i < length; i++) {
      destino += (char)payload[i];
    }

    destino.trim();

    if (destino == "2.0.0" &&
        String(FIRMWARE_VERSION) != destino) {
      otaPending = true;
      Serial.println("OTA: ordre de canvi a 2.0.0 rebuda");
    } else {
      Serial.println("OTA: ordre ignorada");
    }

    return;
  }

  // ----------------------------------------------
  // Pausa y reanudacion
  // ----------------------------------------------

  if (receivedTopic == TOPIC_CMD_TRANSMISSIO) {
    String command;
    command.reserve(length);

    for (unsigned int i = 0; i < length; i++) {
      command += (char)payload[i];
    }

    if (command == "pause") {
      transmissionRunning = false;
    } else if (command == "resume") {
      if (!transmissionRunning) {
        lastTelemetry = millis();
      }

      transmissionRunning = true;
    } else {
      Serial.println("Ordre de transmissio invalida");
      return;
    }

    publishTransmissionState();

    Serial.print("Transmissio: ");
    Serial.println(
      transmissionRunning ? "running" : "paused"
    );

    if (!resetFeedback) {
      showScreen();
    }

    return;
  }

  // ----------------------------------------------
  // Configuracion JSON
  // ----------------------------------------------

  const String prefix =
    "uvic/se2627/sergiocana/node01/config/";

  if (!receivedTopic.startsWith(prefix)) {
    return;
  }

  JsonDocument doc;

  if (deserializeJson(doc, payload, length)) {
    Serial.println("Configuracio rebutjada: JSON invalid");
    return;
  }

  if (!doc["id"].is<const char*>() ||
      !doc["parametre"].is<const char*>()) {
    Serial.println("Configuracio rebutjada: camps invalids");
    return;
  }

  String id = doc["id"].as<String>();
  String parameter = doc["parametre"].as<String>();

  if (id.length() == 0 || id.length() > 100) {
    Serial.println("Configuracio rebutjada: id invalid");
    return;
  }

  if (receivedTopic != prefix + parameter) {
    Serial.println("Configuracio rebutjada: topic incorrecte");
    return;
  }

  // ----------------------------------------------
  // Periodo de telemetria: 1-60 segundos
  // ----------------------------------------------

  if (parameter == "periode") {
    if (!doc["valor"].is<int>()) {
      Serial.println("Periode rebutjat: cal un enter");

      publishConfigAck(
        id, parameter,
        TELEMETRY_INTERVAL / 1000UL,
        false, "tipus invalid"
      );

      return;
    }

    int seconds = doc["valor"].as<int>();

    if (seconds < 1 || seconds > 60) {
      Serial.println("Periode rebutjat: rang 1-60");

      publishConfigAck(
        id, parameter,
        TELEMETRY_INTERVAL / 1000UL,
        false, "rang 1-60"
      );

      return;
    }

    unsigned long newInterval = seconds * 1000UL;

    if (TELEMETRY_INTERVAL != newInterval) {
      TELEMETRY_INTERVAL = newInterval;
      lastTelemetry = millis();
    }

    Serial.printf("Periode aplicat: %d segons\n", seconds);

    publishConfigAck(
      id, parameter,
      TELEMETRY_INTERVAL / 1000UL,
      true, ""
    );

    if (!resetFeedback) {
      showScreen();
    }

    return;
  }

  // ----------------------------------------------
  // Configuracion de umbrales
  // ----------------------------------------------

  bool isTemp = parameter == "temp_min" ||
                parameter == "temp_max";

  bool isHum = parameter == "hum_min" ||
               parameter == "hum_max";

  if (!isTemp && !isHum) {
    Serial.println("Configuracio rebutjada: parametre desconegut");
    return;
  }

  float currentLimit;

  if (parameter == "temp_min") {
    currentLimit = tempMin;
  } else if (parameter == "temp_max") {
    currentLimit = tempMax;
  } else if (parameter == "hum_min") {
    currentLimit = humMin;
  } else {
    currentLimit = humMax;
  }

  bool numeric =
    !doc["valor"].is<bool>() &&
    (doc["valor"].is<int>() ||
     doc["valor"].is<float>() ||
     doc["valor"].is<double>());

  if (!numeric) {
    Serial.println("Llindar rebutjat: cal un numero");

    publishConfigAck(
      id, parameter, currentLimit,
      false, "tipus invalid"
    );

    return;
  }

  float value = doc["valor"].as<float>();

  bool validRange = isfinite(value);

  if (isTemp) {
    validRange = validRange && value >= -40 && value <= 80;
  } else {
    validRange = validRange && value >= 0 && value <= 100;
  }

  if (!validRange) {
    Serial.println("Llindar rebutjat: fora de rang");

    publishConfigAck(
      id, parameter, currentLimit,
      false, "fora de rang"
    );

    return;
  }

  if (parameter == "temp_min") {
    tempMin = value;
    alarmTempDirty = true;
  } else if (parameter == "temp_max") {
    tempMax = value;
    alarmTempDirty = true;
  } else if (parameter == "hum_min") {
    humMin = value;
    alarmHumDirty = true;
  } else {
    humMax = value;
    alarmHumDirty = true;
  }

  Serial.printf(
    "Llindar aplicat: %s = %.1f\n",
    parameter.c_str(),
    value
  );

  if (tempMin > tempMax || humMin > humMax) {
    Serial.println(
      "ATENCIO: minim superior al maxim; ajusteu els sliders"
    );
  }

  publishConfigAck(id, parameter, value, true, "");

  evaluateAlarms();

  if (!resetFeedback) {
    showScreen();
  }
}

// ==================================================
// ACTUALIZACION OTA DESDE RASPBERRY PI
// ==================================================

void checkOTA() {
  if (!otaPending) {
    return;
  }

  otaPending = false;

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("OTA: WiFi no disponible");
    return;
  }

  if (mqttClient.connected()) {
    mqttClient.publish(
      TOPIC_OTA_STATUS,
      "descarregant",
      false
    );
  }

  Serial.printf(
    "OTA: firmware actual %s\n",
    FIRMWARE_VERSION
  );

  Serial.printf(
    "OTA: descarregant %s\n",
    OTA_URL
  );

  WiFiClient otaTransport;

  httpUpdate.rebootOnUpdate(true);

  t_httpUpdate_return result =
    httpUpdate.update(otaTransport, OTA_URL);

  switch (result) {
    case HTTP_UPDATE_FAILED:
      Serial.printf(
        "OTA ERROR (%d): %s\n",
        httpUpdate.getLastError(),
        httpUpdate.getLastErrorString().c_str()
      );

      if (mqttClient.connected()) {
        mqttClient.publish(
          TOPIC_OTA_STATUS,
          "error",
          false
        );
      }
      break;

    case HTTP_UPDATE_NO_UPDATES:
      Serial.println("OTA: no hi ha actualitzacio");
      break;

    case HTTP_UPDATE_OK:
      Serial.println("OTA: instal·lada, reiniciant");
      break;
  }
}

// ==================================================
// SETUP
// ==================================================

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);

  Serial.begin(115200);
  delay(500);

  Serial.print("Version firmware: ");
  Serial.println(FIRMWARE_VERSION);

  M5.Display.setTextSize(1);

  Serial.println();
  Serial.println(
    "=== P3 MQTT: TELEMETRIA, CONTROL I ALARMES ==="
  );

  dht.begin();
  setupBLE();

  uint64_t chipId = ESP.getEfuseMac();

  char clientId[40];

  snprintf(
    clientId,
    sizeof(clientId),
    "sergiocana-node01-%04X%08X",
    (unsigned int)(chipId >> 32),
    (unsigned int)(chipId & 0xFFFFFFFFULL)
  );

  mqttClientId = clientId;

  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setBufferSize(768);
  mqttClient.setKeepAlive(60);
  mqttClient.setSocketTimeout(2);

  Serial.print("Client MQTT: ");
  Serial.println(mqttClientId);

  if (loadCredentials()) {
    startWiFi();
  } else {
    setState("SENSE CREDENCIALS");
    Serial.println("Envia les credencials per BLE");
  }
}

// ==================================================
// LOOP
// ==================================================

void loop() {
  checkFactoryResetButton();
  processCredentials();
  checkWiFiConnection();
  checkMQTTConnection();
  updateSensor();
  flushAlarmStates();
  sendTelemetry();
  checkOTA();

  delay(5);
}
