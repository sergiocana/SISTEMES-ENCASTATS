# P2 - Configuració de l'ESP32

Pràctica de Sistemes Encastats centrada en el provisioning Wi-Fi mitjançant BLE, persistència de credencials a NVS, restabliment de fàbrica, lectura del DHT22 i publicació de telemetria per REST a Node-RED.

## Estructura

- `firmware/Codi_P2/`
  - Codi de l'ESP32.

- `flows/`
  - Flow de Node-RED utilitzat per implementar l'API REST i desar la telemetria en format JSONL.

- `docs/`
  - Informe de la pràctica.
  - Estudi previ.
  - Evidències i captures.

## Funcionalitats principals

- Servidor GATT propi.
- Provisioning Wi-Fi per BLE.
- Persistència de credencials a NVS.
- Restabliment de fàbrica.
- Temperatura per BLE.
- Telemetria REST cap a Node-RED.