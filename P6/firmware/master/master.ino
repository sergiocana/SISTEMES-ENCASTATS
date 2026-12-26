// node1: cambra 1 + passarel·la ESP-NOW <-> MQTT
#include <M5Unified.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include <DHTesp.h>  // "DHT sensor library for ESPx" (beegee_tokyo)
#include "missatges.h"
#include "provisio.h"
#include "ota.h"

#define FW_VERSIO    "0.3.2"
#define DHT_PIN      6
#define MAX_NODES    8                 // nodes[i] = node(i+2)
#define RASPBERRY_IP "10.11.2.108"
#define MQTT_USER    "node1"
#define MQTT_PASS    "night"           // <-- contrasenya de l'usuari node1 al Mosquitto
#define BUF_TEL      64                // lectures guardades mentre no hi ha broker

struct Node {
  bool usat, online;
  uint8_t mac[6];
  uint32_t vist;                       // millis() de l'últim missatge
  // configuració vigent (l'última de cambres/nodeX/config/set)
  char cfgId[40];
  char nom[16];
  uint16_t periode;
  uint8_t transmissio;
  uint32_t idCfg;                      // hash de cfgId (0 = encara no n'hi ha)
  // ordre que espera ACK (una per node)
  uint8_t pend[sizeof(MsgOtaOferta)];
  uint8_t pendLen, intents;
  uint32_t pendId, pendT;
  // oferta OTA pendent de lliurar al node
  MsgOtaOferta ota;
  bool otaPendent;
};

struct Rx { uint8_t mac[6]; uint8_t len; uint8_t d[250]; };
struct Lectura { uint8_t node; uint16_t seq; float t, h; time_t ts; };

Node nodes[MAX_NODES];
uint32_t tNous[MAX_NODES] = {};        // últim cambres/nous/hola publicat per a cada número
Lectura buf[BUF_TEL];
uint8_t bufIni = 0, bufN = 0;

// el node1 també és una cambra
char cfgId1[40] = "", nom1[16] = "node1";
uint16_t periode1 = 10, seq = 0, seq1 = 0;
uint8_t transmissio1 = 1, causes1 = 0;
uint32_t tLectura = 0, tMqtt = 0, tDiag = 0;

QueueHandle_t cua;
DHTesp dht;  // la DHT d'Adafruit bloqueja les interrupcions massa estona al core 3.x (watchdog)
WiFiClient wifiCli;
PubSubClient mqtt(wifiCli);

// ---------- utilitats ----------

uint32_t fnv(const char* s) {          // id de text (MQTT) -> id de 32 bits (ESP-NOW)
  uint32_t h = 2166136261u;
  while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
  return h | 1;
}

void isoTs(time_t t, char* out) { strftime(out, 21, "%Y-%m-%dT%H:%M:%SZ", gmtime(&t)); }

void macTxt(const uint8_t* m, char* out) {
  sprintf(out, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
}

bool macBin(const char* s, uint8_t* m) {
  return sscanf(s, "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) == 6;
}

void publica(uint8_t node, const char* sub, const char* txt, bool retain) {
  char t[48];
  snprintf(t, sizeof t, "cambres/node%u/%s", node, sub);
  mqtt.publish(t, txt, retain);
}

void publicaJson(uint8_t node, const char* sub, JsonDocument& d, bool retain) {
  char s[256];
  serializeJson(d, s, sizeof s);
  publica(node, sub, s, retain);
}

// ---------- telemetria, amb búffer si no hi ha broker ----------

bool enviaLectura(const Lectura& l) {
  if (!mqtt.connected()) return false;
  char ts[21], s[96], t[40];
  isoTs(l.ts, ts);
  snprintf(s, sizeof s, "{\"t\":%.1f,\"h\":%.1f,\"seq\":%u,\"ts\":\"%s\"}", l.t, l.h, l.seq, ts);
  snprintf(t, sizeof t, "cambres/node%u/telemetria", l.node);
  return mqtt.publish(t, s);
}

void telemetria(uint8_t node, uint16_t sq, float t, float h) {
  Lectura l{node, sq, t, h, time(nullptr)};
  Serial.printf("[TEL] node%u T=%.1f H=%.1f\n", node, t, h);
  if (!bufN && enviaLectura(l)) return;
  buf[(bufIni + bufN) % BUF_TEL] = l;  // ple: es perd la més antiga
  if (bufN < BUF_TEL) bufN++;
  else bufIni = (bufIni + 1) % BUF_TEL;
}

void buidaBuffer() {
  while (bufN && enviaLectura(buf[bufIni])) {
    bufIni = (bufIni + 1) % BUF_TEL;
    bufN--;
  }
}

// ---------- ESP-NOW ----------

void guarda(const uint8_t* mac, const uint8_t* d, int len) {  // corre a la tasca WiFi: només copia
  if (len < (int)sizeof(Cap) || len > 250) return;
  Rx r;
  memcpy(r.mac, mac, 6);
  r.len = len;
  memcpy(r.d, d, len);
  xQueueSend(cua, &r, 0);
}

void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int len) {
  guarda(info->src_addr, d, len);
}

void envia(uint8_t i, const void* m, uint8_t len, bool ambAck) {
  Node& n = nodes[i];
  esp_now_send(n.mac, (const uint8_t*)m, len);
  if (!ambAck) return;
  memcpy(n.pend, m, len);
  memcpy(&n.pendId, (const uint8_t*)m + sizeof(Cap), 4);
  n.pendLen = len;
  n.pendT = millis();
  n.intents = 1;
}

void enviaConfig(uint8_t i) {
  Node& n = nodes[i];
  if (!n.idCfg) return;
  MsgConfig m{};
  m.c = {CONFIG, uint8_t(i + 2), seq++};
  m.id = n.idCfg;
  strlcpy(m.nom, n.nom, sizeof m.nom);
  m.periode = n.periode;
  m.transmissio = n.transmissio;
  envia(i, &m, sizeof m, true);
}

void enviaAlarma(uint8_t i, uint8_t causes) {
  MsgAlarma m{};
  m.c = {ALARMA, uint8_t(i + 2), seq++};
  m.id = esp_random() | 1;
  m.estat = causes != 0;
  m.causes = causes;
  envia(i, &m, sizeof m, true);
}

void configAck(uint8_t node, const char* id, const char* nom, uint16_t periode, uint8_t transmissio, bool ok) {
  JsonDocument d;
  d["id"] = id;
  d["nom"] = nom;
  d["periode"] = periode;
  d["transmissio"] = (bool)transmissio;
  d["ok"] = ok;
  if (!ok) d["error"] = "periode fora de rang (2-60 s)";
  publicaJson(node, "config/ack", d, true);
}

void estatOta(uint8_t node, uint8_t e, const char* versio) {
  char s[80];
  snprintf(s, sizeof s, "{\"estat\":\"%s\",\"versio\":\"%.11s\"}", nomEstatOta(e), versio);
  publica(node, "ota/estat", s, false);
  Serial.printf("[OTA] node%u %s %.11s\n", node, nomEstatOta(e), versio);
}

void estat(uint8_t node, bool online) {
  publica(node, "estat", online ? "online" : "offline", true);
  Serial.printf("[ESTAT] node%u %s\n", node, online ? "online" : "offline");
}

void nouNode(const Rx& r, uint8_t node) {  // HOLA d'un node que no és a cambres/node1/peers
  if (((const Cap*)r.d)->tipus != HOLA || r.len != sizeof(MsgHola) || !mqtt.connected()) return;
  uint32_t& t = tNous[node - 2];
  if (t && millis() - t < 30000) return;  // mentre busca canal envia HOLA molt sovint
  t = millis();
  const MsgHola* m = (const MsgHola*)r.d;
  char mac[18], ts[21], s[160];
  macTxt(r.mac, mac);
  isoTs(time(nullptr), ts);
  snprintf(s, sizeof s, "{\"node\":\"node%u\",\"mac\":\"%s\",\"versio\":\"%.12s\",\"ts\":\"%s\"}", node, mac, m->versio, ts);
  mqtt.publish("cambres/nous/hola", s);
  Serial.printf("[NOU] node%u %s\n", node, mac);
}

void processa(const Rx& r) {
  const Cap* c = (const Cap*)r.d;
  if (c->node < 2 || c->node >= MAX_NODES + 2) return;
  uint8_t i = c->node - 2;
  Node& n = nodes[i];
  if (!n.usat || memcmp(n.mac, r.mac, 6)) return nouNode(r, c->node);

  if (c->tipus == HOLA && r.len == sizeof(MsgHola)) {
    MsgAck a{};
    a.c = {ACK, c->node, seq++};
    a.tipusConfirmat = HOLA;
    a.ok = 1;
    envia(i, &a, sizeof a, false);     // així el node aprèn la MAC del master
    bool enCurs = n.pendLen && n.pendId == n.idCfg;
    if (((const MsgHola*)r.d)->idConfig != n.idCfg && !enCurs) enviaConfig(i);
  } else if (c->tipus == TELEMETRIA && r.len == sizeof(MsgTelemetria)) {
    const MsgTelemetria* m = (const MsgTelemetria*)r.d;
    telemetria(c->node, c->seq, m->t, m->h);
  } else if (c->tipus == ACK && r.len == sizeof(MsgAck)) {
    const MsgAck* m = (const MsgAck*)r.d;
    if (n.pendLen && m->id == n.pendId) {
      n.pendLen = 0;
      if (m->tipusConfirmat == OTA_OFERTA) n.otaPendent = false;
      if (m->tipusConfirmat == CONFIG) configAck(c->node, n.cfgId, n.nom, n.periode, n.transmissio, m->ok);
    }
  } else if (c->tipus == OTA_ESTAT && r.len == sizeof(MsgOtaEstat)) {
    const MsgOtaEstat* m = (const MsgOtaEstat*)r.d;
    char v[12];
    strlcpy(v, m->versio, sizeof v);
    estatOta(c->node, m->estat, v);
  } else {
    return;
  }

  n.vist = millis();
  if (!n.online) {
    n.online = true;
    estat(c->node, true);
  }
}

void vigila() {
  uint32_t ara = millis();
  for (uint8_t i = 0; i < MAX_NODES; i++) {
    Node& n = nodes[i];
    if (!n.usat) continue;
    if (n.pendLen && ara - n.pendT >= 2000) {
      if (n.intents >= 5) {
        n.pendLen = 0;
        Serial.printf("[ERROR] node%u no confirma\n", i + 2);
      } else {
        esp_now_send(n.mac, n.pend, n.pendLen);
        n.pendT = ara;
        n.intents++;
      }
    }
    if (n.otaPendent && !n.pendLen && n.online) envia(i, &n.ota, sizeof n.ota, true);
    uint32_t limit = n.transmissio ? 3000UL * n.periode : 30000UL;
    if (n.online && ara - n.vist > limit) {
      n.online = false;
      estat(i + 2, false);
    }
  }
}

// ---------- llista de nodes: cambres/node1/peers, còpia a NVS ----------

void registra(uint8_t i, const uint8_t* mac) {
  Node& n = nodes[i];
  if (n.usat && !memcmp(n.mac, mac, 6)) return;
  if (n.usat) esp_now_del_peer(n.mac);
  n = Node{};
  n.usat = true;
  n.periode = 10;
  n.transmissio = 1;
  snprintf(n.nom, sizeof n.nom, "node%u", i + 2);
  memcpy(n.mac, mac, 6);
  esp_now_peer_info_t p{};
  memcpy(p.peer_addr, mac, 6);         // canal 0 = el de l'AP
  esp_now_add_peer(&p);
}

void desaNodes() {
  uint8_t macs[MAX_NODES][6] = {};
  for (uint8_t i = 0; i < MAX_NODES; i++)
    if (nodes[i].usat) memcpy(macs[i], nodes[i].mac, 6);
  Preferences p;
  p.begin("nodes", false);
  p.putBytes("macs", macs, sizeof macs);
  p.end();
}

void carregaNodes() {  // així, sense broker, el master ja sap quins nodes té
  uint8_t macs[MAX_NODES][6] = {};
  Preferences p;
  p.begin("nodes", true);
  p.getBytes("macs", macs, sizeof macs);
  p.end();
  const uint8_t zero[6] = {};
  for (uint8_t i = 0; i < MAX_NODES; i++)
    if (memcmp(macs[i], zero, 6)) registra(i, macs[i]);
}

// {"nodes":[{"node":"node2","mac":"30:C9:22:..."}, ...]}
void peers(JsonDocument& d) {
  bool hiEs[MAX_NODES] = {};
  for (JsonObject o : d["nodes"].as<JsonArray>()) {
    unsigned num = 0;
    uint8_t mac[6];
    if (sscanf(o["node"] | "", "node%u", &num) != 1 || num < 2 || num >= MAX_NODES + 2) continue;
    if (!macBin(o["mac"] | "", mac)) continue;
    registra(num - 2, mac);
    hiEs[num - 2] = true;
  }
  for (uint8_t i = 0; i < MAX_NODES; i++) {
    if (hiEs[i] || !nodes[i].usat) continue;
    esp_now_del_peer(nodes[i].mac);    // baixa
    nodes[i].usat = false;
  }
  desaNodes();
}

// ---------- ordres per MQTT ----------

// {"id":"…","nom":"…","periode":10,"transmissio":true}
void configSet(uint8_t node, JsonDocument& d) {
  const char* id = d["id"] | "";
  const char* nom = d["nom"] | "";
  uint16_t periode = d["periode"] | 0;
  uint8_t transmissio = d["transmissio"] | true;
  if (!*id) return;
  bool ok = periode >= 2 && periode <= 60;

  if (node == 1) {
    if (ok && strcmp(id, cfgId1)) {    // id repetit: no es torna a aplicar, però sí l'ack
      strlcpy(cfgId1, id, sizeof cfgId1);
      if (*nom) strlcpy(nom1, nom, sizeof nom1);
      periode1 = periode;
      transmissio1 = transmissio;
      pantalla();
    }
    return configAck(1, id, nom1, periode, transmissio, ok);
  }

  if (node < 2 || node >= MAX_NODES + 2 || !nodes[node - 2].usat) return;
  Node& n = nodes[node - 2];
  if (!ok) return configAck(node, id, n.nom, periode, transmissio, false);
  strlcpy(n.cfgId, id, sizeof n.cfgId);
  if (*nom) strlcpy(n.nom, nom, sizeof n.nom);
  n.periode = periode;
  n.transmissio = transmissio;
  n.idCfg = fnv(id);
  enviaConfig(node - 2);               // si el node és apagat, la rep amb el proper HOLA
}

// {"estat":"on","causes":["t","h","rosada"]}
void alarma(uint8_t node, JsonDocument& d) {
  uint8_t causes = 0;
  if (!strcmp(d["estat"] | "off", "on"))
    for (JsonVariant v : d["causes"].as<JsonArray>()) {
      const char* c = v | "";
      if (!strcmp(c, "t")) causes |= CAUSA_T;
      else if (!strcmp(c, "h")) causes |= CAUSA_H;
      else if (!strcmp(c, "rosada")) causes |= CAUSA_ROSADA;
    }
  if (node == 1) {
    causes1 = causes;
    pantalla();
  } else if (node >= 2 && node < MAX_NODES + 2 && nodes[node - 2].usat) {
    enviaAlarma(node - 2, causes);
  }
}

// {"id":"…","versio":"0.2.0","url":"http://…/ota/fw/node2-0.2.0.bin","md5":"…"}
void otaOferta(uint8_t node, JsonDocument& d) {
  const char* id = d["id"] | "";
  const char* versio = d["versio"] | "";
  const char* url = d["url"] | "";
  const char* md5 = d["md5"] | "";
  if (!*id || !*versio || strlen(versio) > 11 || strlen(url) > 95 || strlen(url) < 10 || strlen(md5) != 32) return;
  if (node == 1) {
    if (!strcmp(versio, FW_VERSIO)) return estatOta(1, OTA_JA, FW_VERSIO);  // idempotent
    estatOta(1, OTA_BAIXANT, versio);
    mqtt.loop();
    M5.Display.fillScreen(TFT_BLUE);
    M5.Display.setCursor(0, 0);
    M5.Display.printf("OTA\n%s\n", versio);
    instalaOta(fnv(id), url, md5);    // no torna
  }
  if (node < 2 || node >= MAX_NODES + 2 || !nodes[node - 2].usat) return;
  Node& n = nodes[node - 2];
  n.ota = MsgOtaOferta{};
  n.ota.c = {OTA_OFERTA, node, seq++};
  n.ota.id = fnv(id);
  strlcpy(n.ota.versio, versio, sizeof n.ota.versio);
  strlcpy(n.ota.url, url, sizeof n.ota.url);
  strlcpy(n.ota.md5, md5, sizeof n.ota.md5);
  n.otaPendent = true;                 // s'envia quan el node és online i no hi ha cap ordre en curs
}

void onMqtt(char* topic, byte* p, unsigned int len) {
  if (!len) return;                    // retingut esborrat
  JsonDocument d;
  if (deserializeJson(d, p, len)) return;
  unsigned node = 0;
  sscanf(topic, "cambres/node%u/", &node);
  if (!strcmp(topic, "cambres/node1/peers")) peers(d);
  else if (strstr(topic, "/config/set")) configSet(node, d);
  else if (strstr(topic, "/alarma")) alarma(node, d);
  else if (strstr(topic, "/ota/oferta")) otaOferta(node, d);
}

void connectaMqtt() {
  if (mqtt.connected() || WiFi.status() != WL_CONNECTED || millis() - tMqtt < 5000) return;
  tMqtt = millis();
  if (!mqtt.connect("node1", MQTT_USER, MQTT_PASS, "cambres/node1/estat", 1, true, "offline")) {
    Serial.printf("[MQTT] error %d\n", mqtt.state());
    return;
  }
  Serial.println("[MQTT] connectat");
  mqtt.publish("cambres/node1/estat", "online", true);
  mqtt.subscribe("cambres/node1/peers", 1);  // primer, perquè els config/set retinguts trobin el node
  mqtt.subscribe("cambres/+/config/set", 1);
  mqtt.subscribe("cambres/+/alarma", 1);
  mqtt.subscribe("cambres/+/ota/oferta", 1);
  uint32_t idOta;
  uint8_t resOta;
  if (llegeixOta(idOta, resOta)) estatOta(1, resOta, FW_VERSIO);  // resultat de la meva última OTA
  for (uint8_t i = 0; i < MAX_NODES; i++)
    if (nodes[i].usat) publica(i + 2, "estat", nodes[i].online ? "online" : "offline", true);
  pantalla();
}

void diag() {
  JsonDocument d;
  d["canal"] = WiFi.channel();
  d["rssi"] = WiFi.RSSI();
  d["versio"] = FW_VERSIO;
  JsonArray v = d["vistos"].to<JsonArray>();
  for (uint8_t i = 0; i < MAX_NODES; i++)
    if (nodes[i].usat && nodes[i].online) v.add(String("node") + (i + 2));
  publicaJson(1, "diag", d, true);
}

// ---------- pantalla i bucle ----------

void pantalla() {
  uint8_t on = 0;
  for (auto& n : nodes) on += n.usat && n.online;
  auto& d = M5.Display;
  d.fillScreen(causes1 ? TFT_RED : TFT_BLACK);
  d.setTextColor(TFT_WHITE);
  d.setCursor(0, 0);
  d.printf("%s\nCanal %u\nOnline %u\n%s\n", nom1, WiFi.channel(), on, mqtt.connected() ? "MQTT ok" : "sense MQTT");
  if (!transmissio1) d.print("PAUSA\n");
  if (causes1 & CAUSA_T) d.print("ALARMA T\n");
  if (causes1 & CAUSA_H) d.print("ALARMA H\n");
  if (causes1 & CAUSA_ROSADA) d.print("ROSADA\n");
}

void setup() {
  M5.begin();
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);            // USB CDC: si ningú llegeix el port, no bloqueja el loop
  M5.Display.setTextSize(2);
  dht.setup(DHT_PIN, DHTesp::DHT22);
  cua = xQueueCreate(16, sizeof(Rx));

  String ssid, clau;
  if (!llegeixCredencials(ssid, clau) || !connectaWifi(ssid, clau)) {
    M5.Display.print("WiFi\nper BLE");
    demanaCredencials("Fleca-node1");
  }
  WiFi.setSleep(false);                // amb estalvi d'energia es perden paquets ESP-NOW
  WiFi.setAutoReconnect(true);
  Serial.printf("node1 v%s  MAC %s  canal %u\n", FW_VERSIO, WiFi.macAddress().c_str(), WiFi.channel());
  configTime(0, 0, RASPBERRY_IP, "pool.ntp.org");

  if (esp_now_init() != ESP_OK) ESP.restart();
  esp_now_register_recv_cb(onRecv);
  carregaNodes();

  mqtt.setServer(RASPBERRY_IP, 1883);
  mqtt.setBufferSize(512);
  mqtt.setKeepAlive(60);               // marge per a talls curts de WiFi (abans 15 s)
  mqtt.setSocketTimeout(5);
  mqtt.setCallback(onMqtt);
  pantalla();
}

void loop() {
  M5.update();
  if (M5.BtnA.pressedFor(5000)) esborraCredencials();

  connectaMqtt();
  mqtt.loop();
  buidaBuffer();

  Rx r;
  while (xQueueReceive(cua, &r, 0)) processa(r);
  vigila();

  uint32_t ara = millis();
  if (ara - tLectura >= periode1 * 1000UL) {
    tLectura = ara;
    if (transmissio1) {
      TempAndHumidity v = dht.getTempAndHumidity();
      if (!isnan(v.temperature) && !isnan(v.humidity)) telemetria(1, seq1++, v.temperature, v.humidity);
    }
    pantalla();
  }
  if (mqtt.connected() && ara - tDiag >= 60000) {
    tDiag = ara;
    diag();
  }
}
