# Gateway Raspberry Pi

## Sistema
- Raspbian GNU/Linux 13 (trixie)
- Debian 13.6
- Kernel: 6.18.50+rpt-rpi-v8
- IP del gateway: 10.11.2.160

## SSH
Accés configurat mitjançant clau pública SSH.

## Node-RED
Node-RED està instal·lat com a servei de systemd.

Comprovacions realitzades:

```bash
systemctl is-enabled nodered
systemctl is-active nodered