const int LED_PIN = 5;
const int BUTTON_PIN = 6;

const unsigned long INTERVALO_LENTO = 1000;
const unsigned long INTERVALO_RAPIDO = 100;
const unsigned long DEBOUNCE_TIME = 50;

bool modoRapido = false;
bool estadoLED = false;

int ultimoEstadoBoton = HIGH;
int estadoBotonEstable = HIGH;

unsigned long ultimoCambioBoton = 0;
unsigned long ultimoCambioLED = 0;

void setup() {
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  Serial.begin(115200);

  digitalWrite(LED_PIN, LOW);

  Serial.println("ESP32 iniciado");
  Serial.println("Modo: LENTO");
}

void loop() {
  int lectura = digitalRead(BUTTON_PIN);

  // Debounce
  if (lectura != ultimoEstadoBoton) {
    ultimoCambioBoton = millis();
  }

  if ((millis() - ultimoCambioBoton) > DEBOUNCE_TIME) {
    if (lectura != estadoBotonEstable) {
      estadoBotonEstable = lectura;

      // Solo cambiar de modo al pulsar
      if (estadoBotonEstable == LOW) {
        modoRapido = !modoRapido;

        Serial.print("Tiempo: ");
        Serial.print(millis());
        Serial.print(" ms | Modo: ");
        Serial.println(modoRapido ? "RAPIDO" : "LENTO");
      }
    }
  }

  ultimoEstadoBoton = lectura;

  // Parpadeo LED
  unsigned long intervalo =
      modoRapido ? INTERVALO_RAPIDO : INTERVALO_LENTO;

  if (millis() - ultimoCambioLED >= intervalo) {
    ultimoCambioLED = millis();

    estadoLED = !estadoLED;
    digitalWrite(LED_PIN, estadoLED);

    Serial.print("Tiempo: ");
    Serial.print(millis());
    Serial.print(" ms | LED: ");
    Serial.print(estadoLED ? "ON" : "OFF");
    Serial.print(" | Modo: ");
    Serial.println(modoRapido ? "RAPIDO" : "LENTO");
  }
}