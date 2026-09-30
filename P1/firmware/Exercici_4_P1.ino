#include <M5Unified.h>
#include <DHT.h>

// -------------------------
// PINES
// -------------------------
const int LED_PIN = 5;
const int BUTTON_PIN = 6;
const int DHT_PIN = 7;

#define DHTTYPE DHT22

DHT dht(DHT_PIN, DHTTYPE);

// Buffer para evitar parpadeos en pantalla
M5Canvas canvas(&M5.Display);

// -------------------------
// LED
// -------------------------
const unsigned long INTERVALO_LENTO = 1000;
const unsigned long INTERVALO_RAPIDO = 100;

bool modoRapido = false;
bool estadoLED = false;

unsigned long ultimoCambioLED = 0;

// -------------------------
// PULSADOR
// -------------------------
const unsigned long DEBOUNCE_TIME = 50;

int ultimoEstadoBoton = HIGH;
int estadoBotonEstable = HIGH;

unsigned long ultimoCambioBoton = 0;

// -------------------------
// DHT22
// -------------------------
float temperatura = 0;
float humedad = 0;

int totalLecturas = 0;
int lecturasFallidas = 0;

unsigned long ultimaLecturaDHT = 0;
const unsigned long INTERVALO_DHT = 2000;

// -------------------------
// PANTALLA
// -------------------------
unsigned long ultimaActualizacionPantalla = 0;
const unsigned long INTERVALO_PANTALLA = 200;


// ========================================
// SETUP
// ========================================
void setup() {

  // Inicializar AtomS3R
  auto cfg = M5.config();
  M5.begin(cfg);

  // LED
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // Pulsador
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // DHT22
  dht.begin();

  // Puerto serie
  Serial.begin(115200);

  // Crear buffer de pantalla
  canvas.createSprite(
    M5.Display.width(),
    M5.Display.height()
  );

  canvas.setTextColor(WHITE, BLACK);

  Serial.println("Sistema iniciado");
}


// ========================================
// LOOP
// ========================================
void loop() {

  M5.update();

  // -------------------------
  // PULSADOR
  // -------------------------
  int lectura = digitalRead(BUTTON_PIN);

  if (lectura != ultimoEstadoBoton) {
    ultimoCambioBoton = millis();
  }

  if ((millis() - ultimoCambioBoton) > DEBOUNCE_TIME) {

    if (lectura != estadoBotonEstable) {

      estadoBotonEstable = lectura;

      if (estadoBotonEstable == LOW) {

        modoRapido = !modoRapido;

        Serial.print("Tiempo: ");
        Serial.print(millis());
        Serial.print(" ms | Modo: ");

        Serial.println(
          modoRapido ? "RAPIDO" : "LENTO"
        );
      }
    }
  }

  ultimoEstadoBoton = lectura;


  // -------------------------
  // LED
  // -------------------------
  unsigned long intervaloLED =
      modoRapido ? INTERVALO_RAPIDO
                 : INTERVALO_LENTO;

  if (millis() - ultimoCambioLED >= intervaloLED) {

    ultimoCambioLED = millis();

    estadoLED = !estadoLED;

    digitalWrite(LED_PIN, estadoLED);
  }


  // -------------------------
  // DHT22
  // -------------------------
  if (millis() - ultimaLecturaDHT >= INTERVALO_DHT) {

    ultimaLecturaDHT = millis();

    float nuevaHumedad = dht.readHumidity();
    float nuevaTemperatura = dht.readTemperature();

    totalLecturas++;

    if (isnan(nuevaHumedad) ||
        isnan(nuevaTemperatura)) {

      lecturasFallidas++;

      Serial.print("Lectura DHT fallida | ");
      Serial.print(lecturasFallidas);
      Serial.print("/");
      Serial.println(totalLecturas);

    } else {

      temperatura = nuevaTemperatura;
      humedad = nuevaHumedad;

      Serial.print("Temperatura: ");
      Serial.print(temperatura);
      Serial.print(" C | Humedad: ");
      Serial.print(humedad);
      Serial.print(" % | Fallos: ");
      Serial.print(lecturasFallidas);
      Serial.print("/");
      Serial.println(totalLecturas);
    }
  }


  // -------------------------
  // PANTALLA
  // -------------------------
  if (millis() - ultimaActualizacionPantalla
      >= INTERVALO_PANTALLA) {

    ultimaActualizacionPantalla = millis();

    actualizarPantalla();
  }
}


// ========================================
// FUNCION PANTALLA
// ========================================
void actualizarPantalla() {

  // Dibujamos primero en memoria
  canvas.fillSprite(BLACK);

  canvas.setTextSize(2);

  canvas.setCursor(5, 10);
  canvas.print("T: ");
  canvas.print(temperatura, 1);
  canvas.println(" C");

  canvas.setCursor(5, 40);
  canvas.print("H: ");
  canvas.print(humedad, 1);
  canvas.println(" %");

  canvas.setCursor(5, 70);
  canvas.print("LED: ");

  if (estadoLED) {
    canvas.println("ON");
  } else {
    canvas.println("OFF");
  }

  canvas.setCursor(5, 100);

  if (modoRapido) {
    canvas.println("RAPIDO");
  } else {
    canvas.println("LENTO");
  }

  // Mostrar el buffer completo de golpe
  canvas.pushSprite(0, 0);
}