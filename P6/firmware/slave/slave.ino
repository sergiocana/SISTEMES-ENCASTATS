// node2, node3...: cambra. Canvia NODE abans de carregar-lo a cada placa.
#include <M5Unified.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <DHTesp.h>  // "DHT sensor library for ESPx" (beegee_tokyo)
#include "missatges.h"
#include "provisio.h"
#include "ota.h"

#define NODE      2  // 2..9
#define FW_VERSIO "0.2.2"
#define DHT_PIN   6

struct Rx { uint8_t mac[6]; uint8_t len; uint8_t d[250]; };

const uint8_t BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
uint8_t master[6];
bool connectat = false;
uint8_t canal = 0;
volatile uint8_t fallits = 0;  // enviaments seguits no confirmats a nivell MAC

const uint8_t idNode = NODE;
char nom[16];
uint16_t periode = 10, seq = 0;
uint8_t transmissio = 1, causes = 0;
uint32_t idConfig = 0, idAlarma = 0;
float t = NAN, h = NAN;
uint32_t tCanal = 0, tEnviament = 0, tHola = 0;
QueueHandle_t cua;
DHTesp dht;  // la DHT d'Adafruit bloqueja les interrupcions massa estona al core 3.x (watchdog)

void guarda(const uint8_t* mac, const uint8_t* d, int len) {
  if (len < (int)sizeof(Cap) || len > 250) return;
  Rx r;
  memcpy(r.mac, mac, 6);
  r.len = len;
  memcpy(r.d, d, len);
  xQueueSend(cua, &r, 0);
}

void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int len) { guarda(info->src_addr, d, len); }

void onSent(const wifi_tx_info_t*, esp_now_send_status_t s) {
  fallits = (s == ESP_NOW_SEND_SUCCESS) ? 0 : fallits + 1;
}

void posaCanal(uint8_t c) {
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(c, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);
}

void enviaHola(const uint8_t* dest) {
  MsgHola m{};
  m.c = {HOLA, idNode, seq++};
  strlcpy(m.versio, FW_VERSIO, sizeof m.versio);
  m.idConfig = idConfig;
  esp_now_send(dest, (const uint8_t*)&m, sizeof m);
}

void enviaAck(uint32_t id, uint8_t tipus, uint8_t ok) {
  MsgAck m{};
  m.c = {ACK, idNode, seq++};
  m.id = id;
  m.tipusConfirmat = tipus;
  m.ok = ok;
  esp_now_send(master, (const uint8_t*)&m, sizeof m);
}

void enviaOtaEstat(uint32_t id, uint8_t e) {
  MsgOtaEstat m{};
  m.c = {OTA_ESTAT, idNode, seq++};
  m.id = id;
  m.estat = e;
  strlcpy(m.versio, FW_VERSIO, sizeof m.versio);
  esp_now_send(master, (const uint8_t*)&m, sizeof m);
}

// Surt de l'ESP-NOW, es connecta a l'AP, es baixa el .bin i reinicia (no torna)
void fesOta(const MsgOtaOferta& o) {
  MsgOtaOferta c = o;                   // la Rx desapareix en tornar a l'ESP-NOW
  c.url[sizeof c.url - 1] = c.md5[sizeof c.md5 - 1] = 0;
  M5.Display.fillScreen(TFT_BLUE);
  M5.Display.setCursor(0, 0);
  M5.Display.printf("%s\nOTA\n%.11s\n", nom, c.versio);
  delay(100);                           // que surtin l'ACK i l'estat
  esp_now_deinit();
  String ssid, clau;
  if (!llegeixCredencials(ssid, clau) || !connectaWifi(ssid, clau)) {
    desaOta(c.id, OTA_ERR_WIFI);
    ESP.restart();
  }
  instalaOta(c.id, c.url, c.md5);
}

void pantalla() {
  auto& d = M5.Display;
  d.fillScreen(causes ? TFT_RED : TFT_BLACK);
  d.setTextColor(TFT_WHITE);
  d.setCursor(0, 0);
  d.printf("%s\n", nom);
  if (!isnan(t)) d.printf("%.1f C\n%.0f %%\n", t, h);
  if (!connectat) d.print("Buscant...\n");
  else if (!transmissio) d.print("PAUSA\n");
  if (causes & CAUSA_T) d.print("ALARMA T\n");
  if (causes & CAUSA_H) d.print("ALARMA H\n");
  if (causes & CAUSA_ROSADA) d.print("ROSADA\n");
}

void processa(const Rx& r) {
  const Cap* c = (const Cap*)r.d;
  if (!connectat) {
    // Els HOLA dels altres nodes també arriben: només el master envia ACK o CONFIG
    if (c->tipus != ACK && c->tipus != CONFIG) return;
    memcpy(master, r.mac, 6);
    esp_now_peer_info_t p{};
    memcpy(p.peer_addr, master, 6);
    if (!esp_now_is_peer_exist(master)) esp_now_add_peer(&p);
    connectat = true;
    fallits = 0;
    Serial.printf("Master trobat al canal %u\n", canal);
    uint32_t idOta;
    uint8_t resOta;
    if (llegeixOta(idOta, resOta)) enviaOtaEstat(idOta, resOta);  // resultat de l'última OTA
  }
  if (memcmp(r.mac, master, 6)) return;
  Serial.printf("[RX] tipus %u, %u bytes\n", c->tipus, r.len);

  if (c->tipus == CONFIG && r.len == sizeof(MsgConfig)) {
    const MsgConfig* m = (const MsgConfig*)r.d;
    bool ok = m->periode >= 2 && m->periode <= 60;
    if (ok && m->id != idConfig) {  // id repetit: no es torna a aplicar
      idConfig = m->id;  // el nom no es toca: sempre nodeX, del codi
      periode = m->periode;
      transmissio = m->transmissio;
    }
    enviaAck(m->id, CONFIG, ok);
  } else if (c->tipus == ALARMA && r.len == sizeof(MsgAlarma)) {
    const MsgAlarma* m = (const MsgAlarma*)r.d;
    if (m->id != idAlarma) {
      idAlarma = m->id;
      causes = m->estat ? m->causes : 0;
    }
    enviaAck(m->id, ALARMA, 1);
  } else if (c->tipus == OTA_OFERTA && r.len == sizeof(MsgOtaOferta)) {
    const MsgOtaOferta* m = (const MsgOtaOferta*)r.d;
    enviaAck(m->id, OTA_OFERTA, 1);
    if (!strncmp(m->versio, FW_VERSIO, sizeof m->versio)) {
      enviaOtaEstat(m->id, OTA_JA);    // idempotent: ja tinc aquesta versió
    } else {
      enviaOtaEstat(m->id, OTA_REBUDA);
      fesOta(*m);
    }
  }
  pantalla();
}

void setup() {
  M5.begin();
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // USB CDC: si ningú llegeix el port, no bloqueja el loop
  M5.Display.setTextSize(2);
  dht.setup(DHT_PIN, DHTesp::DHT22);
  cua = xQueueCreate(8, sizeof(Rx));

  String ssid, clau;
  if (!llegeixCredencials(ssid, clau)) {
    char nomBle[16];
    snprintf(nomBle, sizeof nomBle, "Fleca-node%u", NODE);
    M5.Display.print("WiFi\nper BLE");
    demanaCredencials(nomBle);  // reinicia; la WiFi només es farà servir per a l'OTA
  }
  snprintf(nom, sizeof nom, "node%u", idNode);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  if (esp_now_init() != ESP_OK) ESP.restart();
  uint8_t mac[6];
  esp_wifi_get_mac(WIFI_IF_STA, mac);
  Serial.printf("node%u  MAC %02X:%02X:%02X:%02X:%02X:%02X\n", idNode, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  esp_now_register_recv_cb(onRecv);
  esp_now_register_send_cb(onSent);
  esp_now_peer_info_t p{};
  memcpy(p.peer_addr, BROADCAST, 6);
  esp_now_add_peer(&p);
  pantalla();
}

void loop() {
  M5.update();
  if (M5.BtnA.pressedFor(5000)) esborraCredencials();

  Rx r;
  while (xQueueReceive(cua, &r, 0)) processa(r);
  uint32_t ara = millis();

  if (!connectat) {  // recerca: HOLA en broadcast a cada canal
    if (ara - tCanal >= 300) {
      tCanal = ara;
      canal = canal % 13 + 1;
      posaCanal(canal);
      enviaHola(BROADCAST);
    }
    return;
  }

  if (fallits >= 3) {  // el master no respon: tornem a buscar
    connectat = false;
    esp_now_del_peer(master);
    Serial.println("Master perdut");
    pantalla();
    return;
  }

  if (transmissio && ara - tEnviament >= periode * 1000UL) {
    tEnviament = ara;
    TempAndHumidity v = dht.getTempAndHumidity();
    t = v.temperature;
    h = v.humidity;
    if (!isnan(t) && !isnan(h)) {
      MsgTelemetria m{};
      m.c = {TELEMETRIA, idNode, seq++};
      m.t = t;
      m.h = h;
      esp_now_send(master, (const uint8_t*)&m, sizeof m);
      Serial.printf("[TEL] T=%.1f H=%.1f (fallits %u)\n", t, h, fallits);
    } else {
      enviaHola(master);  // sense lectura, però el master sap que el node és viu
      Serial.println("[DHT] lectura fallida: només HOLA");
    }
    pantalla();
  }

  if (!transmissio && ara - tHola >= 10000) {  // senyal de vida en pausa
    tHola = ara;
    enviaHola(master);
  }
}
