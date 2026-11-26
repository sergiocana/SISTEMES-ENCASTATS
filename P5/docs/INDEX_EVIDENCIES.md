# Relació d’evidències · P5 Sistemes Encastats

## Telegram (exercici 1)
- 01_telegram_ajuda.png — Llista de comandes del bot.
- 02_telegram_estat.png — Estat dels nodes node01 a node05.
- 03_telegram_temperatura.png — Consulta /temperatura node01.
- 04_telegram_humitat.png — Consulta /humedad node01.
- 05_telegram_alerta_histeresi.png — Missatge d'alarma a 30 °C i de normalització a 25 °C.

## OTA (exercici 2)
- 06_ota_inici_v1_mqtt.png — Firmware V1.0.0 connectat a MQTT.
- 07_ota_actualitzacio_v1_v2.png — Recepció de l'ordre, descàrrega i arrencada V2.0.0.
- 08_ota_arrencada_v201.png — Firmware V2.0.1 operatiu amb MQTT després de la correcció per USB.
- 15_ota_inject_nodered.png — Configuració del node Inject OTA.

## ThingsBoard (exercici 3)
- 09_thingsboard_pausada.png — Control OFF i confirmació «paused».
- 10_thingsboard_activa.png — Control ON i confirmació «running».
- 11_flux_nodered_p5.png — Diagrama complet dels nodes i connexions.
- 16_telemetria_thingsboard.png — Telemetria temperature, humidity i transmissionStatus.
- 17_export_dashboard_thingsboard.pdf — Exportació PDF de P5 - Monitoratge IoT.

## Alarmes (exercici 4)
- 12_thingsboard_regla_activacio.png — Regla Warning, temperatura ≥ 28 °C.
- 13_thingsboard_regla_restabliment.png — Condició per finalitzar, temperatura ≤ 26 °C.
- 14_thingsboard_historial_alarmes.png — Historial d'alarmes «Cleared».

## Lliurament
El PDF informe_p5.pdf incorpora una selecció de les captures. La resta queda disponible en aquesta carpeta.
La captura d'un tauler addicional diferenciat no figurava entre els fitxers rebuts; afegiu-la si el professor la demana com a evidència independent.

Nota OTA: l'actualització demostrada és V1.0.0 → V2.0.0; la posterior V2.0.1 es va carregar per USB per resoldre la configuració MQTT del binari.
