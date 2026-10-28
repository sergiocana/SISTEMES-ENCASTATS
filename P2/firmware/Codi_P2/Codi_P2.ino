#include <Arduino.h>


#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLE2902.h>

#include <WiFi.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>

#include <M5Unified.h>
#include <DHT.h>


// ==================================================
// DHT22
// ==================================================

#define DHTPIN 7
#define DHTTYPE DHT22

DHT dht(DHTPIN, DHTTYPE);

float lastTemperatureSent = NAN;

float currentTemperature = NAN;
float currentHumidity = NAN;

bool dhtError = false;

unsigned long lastDHTRead = 0;

const unsigned long DHT_INTERVAL = 2000;


// ==================================================
// REST
// ==================================================

const char* NODE_ID = "node01";

const char* REST_URL =
  "http://10.11.1.247:1880/api/telemetria";

unsigned long lastPost = 0;

const unsigned long POST_INTERVAL = 10000;

unsigned long failedPosts = 0;


// ==================================================
// RECONEXIÓN WI-FI
// ==================================================

unsigned long lastReconnectAttempt = 0;

const unsigned long RECONNECT_INTERVAL = 5000;


// ==================================================
// MEDIDAS DE PROVISIONING
// ==================================================

unsigned long provisioningStart = 0;

bool provisioningActive = false;

const int NUM_MEASURES = 5;

Preferences measurePreferences;


// Declaración previa
void calculateProvisioningResults();


// ==================================================
// UUID BLE
// ==================================================

#define SERVICE_UUID \
  "7c81c3d4-8a11-4f42-9c31-91c7b4d9f001"

#define CREDENTIALS_UUID \
  "7c81c3d4-8a11-4f42-9c31-91c7b4d9f002"

#define STATE_UUID \
  "7c81c3d4-8a11-4f42-9c31-91c7b4d9f003"

#define TEMPERATURE_UUID \
  "7c81c3d4-8a11-4f42-9c31-91c7b4d9f004"


// ==================================================
// BLE
// ==================================================

BLECharacteristic *pCredentials;

BLECharacteristic *pState;

BLECharacteristic *pTemperature;

bool deviceConnected = false;


// ==================================================
// NVS
// ==================================================

Preferences preferences;


// ==================================================
// WI-FI
// ==================================================

String wifiSSID = "";

String wifiPassword = "";

const unsigned long WIFI_TIMEOUT = 10000;


// ==================================================
// ESTADO
// ==================================================

String currentState =
  "SENSE CREDENCIALS";


// ==================================================
// BOTÓN RESET
// ==================================================

unsigned long buttonStart = 0;

bool buttonPressed = false;

bool feedbackShown = false;


// ==================================================
// PANTALLA
// ==================================================

void showScreen(String text) {

  M5.Display.clear();

  M5.Display.setCursor(
    5,
    10
  );

  M5.Display.println(
    text
  );
}


// ==================================================
// ACTUALIZAR ESTADO
// ==================================================

void setState(String state) {

  currentState = state;

  Serial.print(
    "Estat: "
  );

  Serial.println(
    state
  );

  pState->setValue(
    state.c_str()
  );

  if (deviceConnected) {

    pState->notify();
  }

  showScreen(
    state
  );
}


// ==================================================
// GUARDAR MEDIDA DE PROVISIONING
// ==================================================

void saveProvisioningMeasurement(
  unsigned long timeMs
) {

  measurePreferences.begin(
    "mesures",
    false
  );


  int count =
    measurePreferences.getInt(
      "count",
      0
    );


  // Solo guardamos las primeras 5 medidas
  if (count < NUM_MEASURES) {

    String key =
      "t" + String(count);


    measurePreferences.putULong(
      key.c_str(),
      timeMs
    );


    count++;


    measurePreferences.putInt(
      "count",
      count
    );
  }


  measurePreferences.end();


  Serial.println();

  Serial.println(
    "================================"
  );

  Serial.print(
    "MESURA PROVISIONING "
  );

  Serial.print(
    count
  );

  Serial.print(
    "/"
  );

  Serial.println(
    NUM_MEASURES
  );


  Serial.print(
    "Temps: "
  );

  Serial.print(
    timeMs
  );

  Serial.println(
    " ms"
  );


  Serial.print(
    "Temps: "
  );

  Serial.print(
    timeMs / 1000.0,
    3
  );

  Serial.println(
    " s"
  );

  Serial.println(
    "================================"
  );


  // Al llegar a 5 calculamos resultados
  if (count == NUM_MEASURES) {

    calculateProvisioningResults();
  }
}


// ==================================================
// CALCULAR MEDIA Y DISPERSIÓN
// ==================================================

void calculateProvisioningResults() {

  measurePreferences.begin(
    "mesures",
    true
  );


  int count =
    measurePreferences.getInt(
      "count",
      0
    );


  if (count < NUM_MEASURES) {

    measurePreferences.end();

    return;
  }


  unsigned long times[
    NUM_MEASURES
  ];


  double sum = 0.0;


  // Leer las 5 medidas
  for (
    int i = 0;
    i < NUM_MEASURES;
    i++
  ) {

    String key =
      "t" + String(i);


    times[i] =
      measurePreferences.getULong(
        key.c_str(),
        0
      );


    sum +=
      times[i];
  }


  measurePreferences.end();


  // Media
  double mean =
    sum /
    NUM_MEASURES;


  // Dispersión = desviación estándar
  double sumSquares =
    0.0;


  for (
    int i = 0;
    i < NUM_MEASURES;
    i++
  ) {

    double difference =
      times[i] -
      mean;


    sumSquares +=
      difference *
      difference;
  }


  double dispersion =
    sqrt(
      sumSquares /
      NUM_MEASURES
    );


  // Mostrar resultados
  Serial.println();

  Serial.println(
    "================================"
  );

  Serial.println(
    "RESULTATS PROVISIONING"
  );

  Serial.println(
    "================================"
  );


  for (
    int i = 0;
    i < NUM_MEASURES;
    i++
  ) {

    Serial.print(
      "Prova "
    );

    Serial.print(
      i + 1
    );

    Serial.print(
      ": "
    );

    Serial.print(
      times[i] /
      1000.0,
      3
    );

    Serial.println(
      " s"
    );
  }


  Serial.println();


  Serial.print(
    "Mitjana: "
  );

  Serial.print(
    mean /
    1000.0,
    3
  );

  Serial.println(
    " s"
  );


  Serial.print(
    "Dispersio: "
  );

  Serial.print(
    dispersion /
    1000.0,
    3
  );

  Serial.println(
    " s"
  );


  Serial.println(
    "================================"
  );
}


// ==================================================
// CONECTAR WI-FI
// ==================================================

bool connectWiFi(
  String ssid,
  String password
) {

  WiFi.mode(
    WIFI_STA
  );


  Serial.print(
    "Connectant a SSID: "
  );

  Serial.println(
    ssid
  );


  // Nunca mostramos la contraseña
  Serial.print(
    "Longitud clau: "
  );

  Serial.println(
    password.length()
  );


  for (
    int intent = 1;
    intent <= 3;
    intent++
  ) {

    Serial.print(
      "Intent "
    );

    Serial.print(
      intent
    );

    Serial.println(
      "/3"
    );


    setState(
      "CONNECTANT"
    );


    WiFi.disconnect(
      true
    );


    delay(
      500
    );


    WiFi.mode(
      WIFI_STA
    );


    WiFi.begin(
      ssid.c_str(),
      password.c_str()
    );


    unsigned long startTime =
      millis();


    while (
      WiFi.status() != WL_CONNECTED &&
      millis() - startTime <
        WIFI_TIMEOUT
    ) {

      delay(
        250
      );

      Serial.print(
        "."
      );
    }


    Serial.println();


    if (
      WiFi.status() ==
      WL_CONNECTED
    ) {

      Serial.println(
        "Wi-Fi connectada!"
      );


      Serial.print(
        "IP: "
      );

      Serial.println(
        WiFi.localIP()
      );


      return true;
    }


    Serial.println(
      "Connexio fallida"
    );
  }


  return false;
}


// ==================================================
// COMPROBAR / RECUPERAR WI-FI
// ==================================================

void checkWiFiConnection() {

  // Wi-Fi conectado
  if (
    WiFi.status() ==
    WL_CONNECTED
  ) {

    // Si veníamos de STANDBY
    if (
      currentState ==
      "STANDBY"
    ) {

      String operationalState =
        "OPERATIU\nIP: " +
        WiFi.localIP().toString();


      setState(
        operationalState
      );


      Serial.println(
        "Wi-Fi recuperada"
      );


      Serial.println(
        "Telemetria REST reactivada"
      );


      lastPost =
        millis();
    }


    return;
  }


  // Wi-Fi perdido
  if (
    currentState.startsWith(
      "OPERATIU"
    )
  ) {

    setState(
      "STANDBY"
    );


    Serial.println(
      "Wi-Fi perduda"
    );


    Serial.println(
      "Telemetria REST pausada"
    );
  }


  // Intentar recuperar Wi-Fi
  if (
    currentState ==
      "STANDBY" &&

    millis() -
      lastReconnectAttempt >=
      RECONNECT_INTERVAL
  ) {

    lastReconnectAttempt =
      millis();


    Serial.println(
      "Intentant recuperar Wi-Fi..."
    );


    WiFi.reconnect();
  }
}


// ==================================================
// GUARDAR CREDENCIALES WI-FI
// ==================================================

void saveCredentials(
  String ssid,
  String password
) {

  preferences.begin(
    "wifi",
    false
  );


  preferences.putString(
    "ssid",
    ssid
  );


  preferences.putString(
    "password",
    password
  );


  preferences.end();


  Serial.println(
    "Credencials guardades a NVS"
  );
}


// ==================================================
// LEER CREDENCIALES WI-FI
// ==================================================

bool loadCredentials() {

  preferences.begin(
    "wifi",
    true
  );


  wifiSSID =
    preferences.getString(
      "ssid",
      ""
    );


  wifiPassword =
    preferences.getString(
      "password",
      ""
    );


  preferences.end();


  if (
    wifiSSID.length() > 0 &&
    wifiPassword.length() > 0
  ) {

    Serial.println(
      "Credencials trobades a NVS"
    );


    Serial.print(
      "SSID: "
    );

    Serial.println(
      wifiSSID
    );


    Serial.print(
      "Longitud clau: "
    );

    Serial.println(
      wifiPassword.length()
    );


    return true;
  }


  Serial.println(
    "No hi ha credencials a NVS"
  );


  return false;
}


// ==================================================
// FACTORY RESET
// ==================================================

void factoryReset() {

  Serial.println();

  Serial.println(
    "RESTABLIMENT DE FABRICA"
  );


  showScreen(
    "ESBORRANT\nCONFIGURACIO..."
  );


  // SOLO borramos el namespace Wi-Fi.
  // Las medidas se guardan en "mesures"
  // y NO se borran.
  preferences.begin(
    "wifi",
    false
  );


  preferences.clear();


  preferences.end();


  Serial.println(
    "NVS Wi-Fi esborrada"
  );


  delay(
    1000
  );


  Serial.println(
    "Reiniciant..."
  );


  ESP.restart();
}


// ==================================================
// BOTÓN RESET
// ==================================================

void checkFactoryResetButton() {

  M5.update();


  if (
    M5.BtnA.wasPressed()
  ) {

    buttonStart =
      millis();


    buttonPressed =
      true;


    feedbackShown =
      false;


    Serial.println(
      "Boto premut"
    );
  }


  if (
    buttonPressed &&
    M5.BtnA.isPressed()
  ) {

    unsigned long heldTime =
      millis() -
      buttonStart;


    // Feedback a partir de 3 s
    if (
      heldTime >= 3000 &&
      !feedbackShown
    ) {

      feedbackShown =
        true;


      Serial.println(
        "Manteniu premut fins als 5 segons..."
      );


      showScreen(
        "RESET?\nManteniu premut..."
      );
    }


    // Factory reset a los 5 s
    if (
      heldTime >= 5000
    ) {

      factoryReset();
    }
  }


  if (
    buttonPressed &&
    M5.BtnA.wasReleased()
  ) {

    unsigned long heldTime =
      millis() -
      buttonStart;


    Serial.print(
      "Boto alliberat als "
    );


    Serial.print(
      heldTime / 1000.0
    );


    Serial.println(
      " segons"
    );


    if (
      heldTime < 5000
    ) {

      Serial.println(
        "No es fa reset"
      );


      showScreen(
        currentState
      );
    }


    buttonPressed =
      false;


    feedbackShown =
      false;
  }
}


// ==================================================
// LEER DHT22
// ==================================================

void updateTemperature() {

  // Leer cada 2 segundos
  if (
    millis() -
      lastDHTRead <
      DHT_INTERVAL
  ) {

    return;
  }


  lastDHTRead =
    millis();


  float temperature =
    dht.readTemperature();


  float humidity =
    dht.readHumidity();


  // Error DHT22
  if (
    isnan(temperature) ||
    isnan(humidity)
  ) {

    Serial.println(
      "Error llegint DHT22"
    );


    dhtError =
      true;


    return;
  }


  // Sensor correcto
  dhtError =
    false;


  currentTemperature =
    temperature;


  currentHumidity =
    humidity;


  String tempText =
    String(
      temperature,
      1
    );


  pTemperature->setValue(
    tempText.c_str()
  );


  Serial.print(
    "Temperatura: "
  );

  Serial.print(
    tempText
  );

  Serial.print(
    " C | Humitat: "
  );

  Serial.print(
    humidity,
    1
  );

  Serial.println(
    " %"
  );


  // Solo NOTIFY si hay central BLE conectado
  if (
    !deviceConnected
  ) {

    return;
  }


  // Primera notificación o cambio >= 0.1 ºC
  if (
    isnan(
      lastTemperatureSent
    ) ||

    abs(
      temperature -
      lastTemperatureSent
    ) >= 0.1
  ) {

    pTemperature->notify();


    lastTemperatureSent =
      temperature;


    Serial.print(
      "Notificacio BLE: "
    );


    Serial.println(
      tempText
    );
  }
}


// ==================================================
// ENVIAR TELEMETRÍA REST
// ==================================================

void sendTelemetry() {

  // Sin Wi-Fi no enviamos
  if (
    WiFi.status() !=
    WL_CONNECTED
  ) {

    return;
  }


  // Solo en OPERATIU
  if (
    !currentState.startsWith(
      "OPERATIU"
    )
  ) {

    return;
  }


  // Cada 10 segundos
  if (
    millis() -
      lastPost <
      POST_INTERVAL
  ) {

    return;
  }


  lastPost =
    millis();


  // Crear JSON
  JsonDocument doc;


  doc["id"] =
    NODE_ID;


  doc["rssi"] =
    WiFi.RSSI();


  doc["uptime"] =
    millis();


  doc["dht_error"] =
    dhtError;


  // Solo enviamos temperatura y humedad
  // cuando el DHT22 funciona
  if (
    !dhtError
  ) {

    doc["temperatura"] =
      round(
        currentTemperature *
        10.0
      ) / 10.0;


    doc["humitat"] =
      round(
        currentHumidity *
        10.0
      ) / 10.0;
  }


  String json;


  serializeJson(
    doc,
    json
  );


  Serial.print(
    "POST -> "
  );


  Serial.println(
    json
  );


  HTTPClient http;


  http.begin(
    REST_URL
  );


  http.addHeader(
    "Content-Type",
    "application/json"
  );


  // ENVÍO DEL JSON
  int httpCode =
    http.POST(
      json
    );


  Serial.print(
    "HTTP code: "
  );


  Serial.println(
    httpCode
  );


  if (
    httpCode == 201
  ) {

    Serial.println(
      "Telemetria desada correctament"
    );
  }

  else {

    failedPosts++;


    Serial.print(
      "Enviaments fallits: "
    );


    Serial.println(
      failedPosts
    );
  }


  if (
    httpCode > 0
  ) {

    String response =
      http.getString();


    Serial.print(
      "Resposta: "
    );


    Serial.println(
      response
    );
  }


  http.end();
}


// ==================================================
// CALLBACK SERVIDOR BLE
// ==================================================

class ServerCallbacks :
  public BLEServerCallbacks {

  void onConnect(
    BLEServer *pServer
  ) override {

    deviceConnected =
      true;


    Serial.println(
      "Mobil connectat per BLE"
    );
  }


  void onDisconnect(
    BLEServer *pServer
  ) override {

    deviceConnected =
      false;


    lastTemperatureSent =
      NAN;


    Serial.println(
      "Mobil desconnectat"
    );


    delay(
      200
    );


    BLEDevice::startAdvertising();


    Serial.println(
      "BLE advertising reiniciat"
    );
  }
};


// ==================================================
// CALLBACK CREDENCIALES BLE
// ==================================================

class CredentialsCallbacks :
  public BLECharacteristicCallbacks {

  void onWrite(
    BLECharacteristic *pCharacteristic
  ) override {

    String value =
      pCharacteristic->getValue();


    if (
      value.length() == 0
    ) {

      return;
    }


    Serial.println(
      "JSON rebut per BLE"
    );


    JsonDocument doc;


    DeserializationError error =
      deserializeJson(
        doc,
        value
      );


    // JSON inválido
    if (
      error
    ) {

      Serial.println(
        "JSON invalid"
      );


      setState(
        "JSON INVALID"
      );


      return;
    }


    // Comprobar campos
    if (
      !doc["ssid"].is<const char *>() ||
      !doc["password"].is<const char *>()
    ) {

      Serial.println(
        "Falten camps"
      );


      setState(
        "JSON INVALID"
      );


      return;
    }


    wifiSSID =
      doc["ssid"].as<String>();


    wifiPassword =
      doc["password"].as<String>();


    if (
      wifiSSID.length() == 0 ||
      wifiPassword.length() == 0
    ) {

      setState(
        "JSON INVALID"
      );


      return;
    }


    Serial.print(
      "SSID rebut: "
    );


    Serial.println(
      wifiSSID
    );


    Serial.print(
      "Longitud clau: "
    );


    Serial.println(
      wifiPassword.length()
    );


    // ==================================================
    // AQUÍ EMPIEZA LA MEDIDA DE PROVISIONING
    // ==================================================

    provisioningStart =
      millis();


    provisioningActive =
      true;


    Serial.println(
      "Cronometre provisioning iniciat"
    );


    // Intentar conectar
    bool connected =
      connectWiFi(
        wifiSSID,
        wifiPassword
      );


    // ==================================================
    // CONEXIÓN CORRECTA
    // ==================================================

    if (
      connected
    ) {

      // ================================================
      // AQUÍ TERMINA LA MEDIDA
      // ================================================

      if (
        provisioningActive
      ) {

        unsigned long provisioningTime =
          millis() -
          provisioningStart;


        provisioningActive =
          false;


        saveProvisioningMeasurement(
          provisioningTime
        );
      }


      saveCredentials(
        wifiSSID,
        wifiPassword
      );


      String operationalState =
        "OPERATIU\nIP: " +
        WiFi.localIP().toString();


      setState(
        operationalState
      );


      lastPost =
        millis();


      Serial.println(
        "Node OPERATIU"
      );


      Serial.println(
        "BLE continua actiu"
      );
    }


    // ==================================================
    // CONEXIÓN FALLIDA
    // ==================================================

    else {

      provisioningActive =
        false;


      setState(
        "SENSE CREDENCIALS"
      );


      Serial.println(
        "3 intents fallits"
      );


      BLEDevice::startAdvertising();
    }
  }
};


// ==================================================
// SETUP
// ==================================================

void setup() {

  auto cfg =
    M5.config();


  M5.begin(
    cfg
  );


  Serial.begin(
    115200
  );


  delay(
    1000
  );


  M5.Display.setTextSize(
    1
  );


  Serial.println();

  Serial.println(
    "=== P2 COMPLETA ==="
  );


  // ==================================================
  // DHT22
  // ==================================================

  dht.begin();


  Serial.println(
    "DHT22 iniciat"
  );


  // ==================================================
  // BLE
  // ==================================================

  BLEDevice::init(
    "P2-ESP32"
  );


  BLEServer *pServer =
    BLEDevice::createServer();


  pServer->setCallbacks(
    new ServerCallbacks()
  );


  BLEService *pService =
    pServer->createService(
      SERVICE_UUID
    );


  // ==================================================
  // CARACTERÍSTICA CREDENCIALES
  // ==================================================

  pCredentials =
    pService->createCharacteristic(
      CREDENTIALS_UUID,

      BLECharacteristic::PROPERTY_WRITE
    );


  pCredentials->setCallbacks(
    new CredentialsCallbacks()
  );


  // ==================================================
  // CARACTERÍSTICA ESTADO
  // ==================================================

  pState =
    pService->createCharacteristic(
      STATE_UUID,

      BLECharacteristic::PROPERTY_READ |
      BLECharacteristic::PROPERTY_NOTIFY
    );


  pState->addDescriptor(
    new BLE2902()
  );


  pState->setValue(
    "SENSE CREDENCIALS"
  );


  // ==================================================
  // CARACTERÍSTICA TEMPERATURA
  // ==================================================

  pTemperature =
    pService->createCharacteristic(
      TEMPERATURE_UUID,

      BLECharacteristic::PROPERTY_READ |
      BLECharacteristic::PROPERTY_NOTIFY
    );


  pTemperature->addDescriptor(
    new BLE2902()
  );


  pTemperature->setValue(
    "--"
  );


  // ==================================================
  // INICIAR SERVICIO BLE
  // ==================================================

  pService->start();


  BLEAdvertising *pAdvertising =
    BLEDevice::getAdvertising();


  pAdvertising->addServiceUUID(
    SERVICE_UUID
  );


  pAdvertising->setScanResponse(
    true
  );


  BLEDevice::startAdvertising();


  Serial.println(
    "BLE advertising actiu"
  );


  // ==================================================
  // MOSTRAR CUÁNTAS MEDIDAS LLEVAMOS
  // ==================================================

  measurePreferences.begin(
    "mesures",
    true
  );


  int savedMeasurements =
    measurePreferences.getInt(
      "count",
      0
    );


  measurePreferences.end();


  Serial.print(
    "Mesures provisioning guardades: "
  );

  Serial.print(
    savedMeasurements
  );

  Serial.print(
    "/"
  );

  Serial.println(
    NUM_MEASURES
  );


  if (
    savedMeasurements >=
    NUM_MEASURES
  ) {

    calculateProvisioningResults();
  }


  // ==================================================
  // COMPROBAR NVS WI-FI
  // ==================================================

  if (
    loadCredentials()
  ) {

    Serial.println(
      "Provant connexio automatica..."
    );


    if (
      connectWiFi(
        wifiSSID,
        wifiPassword
      )
    ) {

      String operationalState =
        "OPERATIU\nIP: " +
        WiFi.localIP().toString();


      currentState =
        operationalState;


      pState->setValue(
        operationalState.c_str()
      );


      showScreen(
        operationalState
      );


      Serial.println(
        "Node operatiu"
      );


      Serial.println(
        "BLE continua actiu"
      );


      lastPost =
        millis();
    }


    else {

      setState(
        "SENSE CREDENCIALS"
      );


      Serial.println(
        "Esperant credencials BLE"
      );
    }
  }


  else {

    setState(
      "SENSE CREDENCIALS"
    );


    Serial.println(
      "Esperant credencials per BLE..."
    );
  }
}


// ==================================================
// LOOP
// ==================================================

void loop() {

  checkFactoryResetButton();

  updateTemperature();

  checkWiFiConnection();

  sendTelemetry();

  delay(
    10
  );
}