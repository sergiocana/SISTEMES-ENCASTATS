# Pràctica 6 · Projecte lliure · Cambres de la fleca

Sistema de supervisió de les cambres d'una fleca. Cada cambra té un node ESP32 amb un DHT22; els nodes es comuniquen per ESP-NOW amb un node passarel·la (`node1`), que és l'únic connectat a la WiFi i reenvia les dades al broker Mosquitto de la Raspberry Pi. Node-RED desa les dades, decideix les alarmes, avisa per Telegram i mostra un tauler; ThingsBoard Cloud rep les mateixes dades a través del broker i ofereix un segon tauler amb accions sobre els nodes.

El sistema respon tres preguntes:

1. Quina cambra està ara mateix fora de les condicions del seu producte (temperatura, humitat o risc de condensació)?
2. Quant temps acumulat ha passat cada cambra fora de condicions avui i aquesta setmana?
3. Alguna cambra ha deixat de reportar?

## Funcionament

1. **Descobriment.** En arrencar, un slave no sap on és el master: envia un HOLA en broadcast a cada canal WiFi de l'1 al 13 (300 ms per canal) fins que el master, que treballa al canal de l'AP, li respon. El master només respon als nodes donats d'alta (número i MAC). Un node desconegut apareix a «Nodes pendents» del tauler de gestió.
2. **Telemetria.** Cada node llegeix el DHT22 i envia temperatura i humitat al master cada període (10 s per defecte, configurable entre 2 i 60 s). En pausa, envia un HOLA cada 10 s perquè se'l distingeixi d'un node caigut. El master hi afegeix l'hora (NTP) i ho publica a `cambres/<node>/telemetria`. Si no hi ha broker, guarda fins a 64 lectures i les envia en reconnectar-se.
3. **Ordres.** Node-RED publica la configuració (`config/set`) i l'estat d'alarma (`alarma`) com a missatges retinguts. El master les passa per ESP-NOW i les reenvia cada 2 s (fins a 5 vegades) fins que el node respon amb un ACK. Cada ordre porta un id: si arriba repetida, el node no la torna a aplicar però sí que la confirma.
4. **Absència.** El master marca un node `offline` si no en rep res en 3 períodes (30 s en pausa). El master té un missatge d'última voluntat (`cambres/node1/estat offline`).
5. **Alarmes.** Node-RED calcula el punt de rosada (Magnus) i compara cada lectura amb els límits del producte de la cambra. Una causa (T, H o rosada) s'activa amb 2 lectures seguides fora i s'esborra amb 2 lectures dins amb marge (0,5 °C, 2 % i marge de rosada ≥ 1,5 °C). Només els canvis d'estat s'envien a Telegram, a InfluxDB i a la pantalla del node, que es posa vermella amb la causa.
6. **OTA.** Es puja el `.bin` a la pàgina `/ota` de Node-RED. El node se'l descarrega ell mateix per HTTP de la Raspberry (model pull), el verifica amb MD5 i reinicia. El master només li passa l'oferta per ESP-NOW, mai el binari.

## Maquinari

| Node | Maquinari | Funció |
| --- | --- | --- |
| `node1` | M5Stack AtomS3R + DHT22 | Passarel·la ESP-NOW ↔ MQTT i sensor del magatzem |
| `node2`…`node9` | M5Stack AtomS3 + DHT22 | Sensor d'una cambra; WiFi només durant l'OTA |
| Gateway | Raspberry Pi | Mosquitto, Node-RED, InfluxDB 1.8 i PostgreSQL |

El DHT22 es connecta a 3,3 V, massa i dades al `G6`. Si s'utilitza un DHT22 sense mòdul, cal afegir la resistència de pull-up entre DATA i VCC.

## Programari

- Firmware del master: [`firmware/master/master.ino`](firmware/master/master.ino).
- Firmware dels slaves: [`firmware/slave/slave.ino`](firmware/slave/slave.ino).
- Tots dos comparteixen `missatges.h` (structs ESP-NOW), `provisio.h` (credencials WiFi per BLE) i `ota.h` (descàrrega i verificació del firmware).
- Biblioteques: M5Unified, DHT sensor library, ArduinoJson (v7) i PubSubClient (només el master). ESP-NOW, BLE, HTTPClient, Update i Preferences formen part de l'entorn ESP32.
- Esquema de particions «8M with spiffs (3MB APP/1.5MB SPIFFS)», amb dues zones d'aplicació per a l'OTA.
- Node-RED: `@flowfuse/node-red-dashboard`, `node-red-contrib-influxdb`, `node-red-contrib-postgresql` i `node-red-contrib-telegrambot`.

## Configuració i posada en marxa

### 1. Gateway (Raspberry Pi)

1. Instal·leu els serveis i habiliteu-los:

   ```bash
   sudo apt install mosquitto mosquitto-clients influxdb influxdb-client postgresql
   bash <(curl -sL https://github.com/node-red/linux-installers/releases/latest/download/update-nodejs-and-nodered-deb)
   sudo systemctl enable --now mosquitto influxdb postgresql nodered
   ```

2. **Mosquitto.** Copieu [`gateway/mosquitto/conf.d/`](gateway/mosquitto/conf.d/) a `/etc/mosquitto/conf.d/` i [`gateway/mosquitto/acl`](gateway/mosquitto/acl) a `/etc/mosquitto/acl`. Creeu els usuaris `node1`, `nodered` i `explorer` amb `sudo mosquitto_passwd /etc/mosquitto/passwd <usuari>`. A `thingsboard.conf`, poseu el token del dispositiu gateway `fleca-gateway` a `remote_username`.
3. **InfluxDB.** Executeu les ordres de [`gateway/influxdb/influx_cambres.txt`](gateway/influxdb/influx_cambres.txt): base `cambres`, polítiques `calenta` (7 dies, per defecte) i `freda` (365 dies), i consulta contínua `cq_1h`.
4. **PostgreSQL.** Executeu [`gateway/postgresql/cambres.sql`](gateway/postgresql/cambres.sql) com a usuari `postgres`: crea la base `cambres`, les taules, els productes i el node1.

### 2. Node-RED

1. Importeu [`flows/p6.json`](flows/p6.json) i desplegueu-lo. Té sis pestanyes: *P6 cambres*, *P6 gestió*, *P6 alarmes*, *P6 monitoratge*, *P6 ThingsBoard* i *P6 OTA*.
2. Introduïu les credencials del broker (usuari `nodered`, sessió persistent), d'InfluxDB, de PostgreSQL i el token del bot de Telegram.
3. Creeu la carpeta on es desen els binaris de l'OTA: `mkdir /home/night/ota`.
4. Taulers: `http://<IP_RASPBERRY>:1880/dashboard/cambres` (monitoratge) i `http://<IP_RASPBERRY>:1880/dashboard/cambres-gestio` (gestió). Pàgina d'OTA: `http://<IP_RASPBERRY>:1880/ota`, sempre amb la IP, perquè els nodes no poden resoldre noms.

### 3. ThingsBoard Cloud

1. Creeu el dispositiu `fleca-gateway` i marqueu-lo com a **gateway**.
2. Importeu el tauler [`gateway/thingsboard/cambres_de_la_fleca.json`](gateway/thingsboard/cambres_de_la_fleca.json). El fitxer [`thingsboard_prompt.md`](gateway/thingsboard/thingsboard_prompt.md) recull la descripció del tauler i de les regles d'alarma del perfil `cambra`.

El pla gratuït admet 5 dispositius, gateway inclòs: hi caben com a màxim 4 nodes.

### 4. Firmware

1. Al `master.ino`, poseu la IP de la Raspberry a `RASPBERRY_IP` i comproveu `MQTT_USER` i `MQTT_PASS` (usuari `node1`). Si la Raspberry canvia de xarxa o d'IP, cal tornar a carregar el master.
2. Al `slave.ino`, poseu el número de node a `#define NODE` (2…9). El nom és fix: `nodeN`.
3. Carregueu el firmware per USB. En la primera arrencada, el node demana la WiFi per BLE (`Fleca-nodeN`): escriviu a la característica de credencials

   ```json
   {"ssid":"Nom de la xarxa","clau":"contrasenya"}
   ```

   Els slaves només fan servir la WiFi per a l'OTA. Mantenir premut el botó 5 s esborra les credencials.
4. Al tauler de gestió, doneu d'alta cada slave quan aparegui a «Nodes pendents».

## Comunicació ESP-NOW

Missatges binaris de `missatges.h`, amb una capçalera comuna `{tipus, node, seq}` de 4 bytes:

| Missatge | Sentit | Contingut | Mida |
| --- | --- | --- | --- |
| `TELEMETRIA` | node → node1 | `t`, `h` | 12 B |
| `HOLA` | node → node1 (broadcast mentre busca) | `versio`, `idConfig` | 20 B |
| `CONFIG` | node1 → node | `id`, `nom`, `periode`, `transmissio` | 27 B |
| `ALARMA` | node1 → node | `id`, `estat`, `causes` (T, H, rosada) | 10 B |
| `ACK` | tots dos sentits | `id`, `tipusConfirmat`, `ok` | 10 B |
| `OTA_OFERTA` | node1 → node | `id`, `versio`, `url`, `md5` | 149 B |
| `OTA_ESTAT` | node → node1 | `id`, `estat`, `versio` | 21 B |

Un slave que falla 3 enviaments seguits considera que ha perdut el master i torna a buscar-lo canal per canal.

## Interfície MQTT

Tots els temes pengen de `cambres/<node>/`. Només el `node1` i Node-RED parlen amb el broker; el `node1` publica en nom dels slaves.

| Tema | Qui publica | Retingut | Contingut |
| --- | --- | --- | --- |
| `telemetria` | node1 | No (QoS 0) | `{"t":22.4,"h":41.0,"seq":1532,"ts":"2026-12-16T14:15:20Z"}` |
| `estat` | node1 | Sí (LWT) | `online` / `offline` |
| `config/set` | Node-RED | Sí | `{"id":"node2-mxq9g7g","nom":"Cambra freda","periode":10,"transmissio":true}` |
| `config/ack` | node1 | Sí | El mateix que `config/set` + `"ok":true` |
| `alarma` | Node-RED | Sí | `{"estat":"on","causes":["h","t"]}` |
| `node1/peers` | Node-RED | Sí | `{"nodes":[{"node":"node2","mac":"14:C1:9F:D4:40:F8"}]}` |
| `nous/hola` | node1 | No | Node encara no donat d'alta |
| `ota/oferta` | Node-RED | Sí | `{"id":"…","versio":"0.2.1","url":"http://<IP>:1880/ota/fw/node2-0.2.1.bin","md5":"…"}` |
| `ota/estat` | node1 | No | `rebuda`, `baixant`, `fet`, `ja_actualitzat`, `error_wifi`, `error_http`, `error_update` |
| `node1/diag` | node1 | Sí | Canal, RSSI, versió i nodes vistos |

Els temes `tb/gw/#` i `tb/gw/in/#` són l'API de gateway de ThingsBoard: el bridge de Mosquitto els reenvia a `v1/gateway/#` i en porta de tornada els atributs i les RPC.

## Dades

### PostgreSQL (base `cambres`)

| Taula | Contingut |
| --- | --- |
| `nodes` | Nodes d'alta: MAC, nom, ubicació, rol, producte, límits, pausa. Una baixa posa `actiu = false` |
| `productes` | Perfils de producte amb els seus límits de T i H |
| `configuracions` | Cada `config/set` enviat, amb l'hora d'enviament i de confirmació del node |
| `comandes` | Totes les accions, amb l'origen (Node-RED o ThingsBoard) |
| `ota` | Actualitzacions ofertes i el seu resultat |
| `pendents` | Nodes que s'han presentat i encara no s'han donat d'alta |
| `sistema` | Període comú |

### InfluxDB (base `cambres`)

| Mesura | Política | Camps |
| --- | --- | --- |
| `ambient` | `calenta` (7 dies) | `t`, `h`, `rosada`, `marge_rosada`, `fora` (tag `node`) |
| `alarmes` | `calenta` | `actiu`, `causes` |
| `ambient_1h` | `freda` (365 dies) | Mitjanes, mínims, màxims i `minuts_fora` per hora (consulta contínua `cq_1h`) |

## Accions des de ThingsBoard

| Acció | RPC | Què fa |
| --- | --- | --- |
| Període comú | `setPeriode` | Envia el període a tots els nodes i respon quan tots l'han confirmat (o als 30 s, amb els que falten) |
| Pausa per node | `setTransmissio` | Atura o reprèn l'enviament d'un node |
| Producte | `setProducte` | Copia els límits del producte al node |

Totes les accions es confirmen i són idempotents: una mateixa RPC repetida retorna la mateixa resposta sense executar-se de nou. La baixa d'un node només es fa des del tauler de gestió de Node-RED.

## Estructura

- `firmware/master/`: firmware del node passarel·la (node1).
- `firmware/slave/`: firmware dels nodes de les cambres.
- `flows/p6.json`: flux importable de Node-RED (sis pestanyes).
- `gateway/mosquitto/`: configuració del broker, l'ACL i el bridge amb ThingsBoard.
- `gateway/influxdb/`: ordres per crear la base, les polítiques i la consulta contínua.
- `gateway/postgresql/`: script de la base `cambres`.
- `gateway/thingsboard/`: tauler de ThingsBoard i la seva descripció.
- `proves/`: procediment i script d'anàlisi de les proves de robustesa.
- `docs/`: memòria, especificació del sistema i guia del codi.
