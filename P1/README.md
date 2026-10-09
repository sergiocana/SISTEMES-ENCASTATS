# P1 · Muntatge de l'entorn de treball

## Equip
Nom de l'equip: no assignat

## Maquinari
- Raspberry Pi
- M5Stack AtomS3R
- LED
- Resistència per al LED
- Polsador
- Sensor DHT22
- Protoboard

## Gateway
Adreça IP del gateway: 10.11.2.160

Sistema:
- Raspbian GNU/Linux 13 (trixie)
- Node-RED configurat com a servei de systemd
- Accés SSH mitjançant clau pública

## Posada en marxa des de zero

### 1. Raspberry Pi
1. Engegar la Raspberry Pi.
2. Connectar-la a la xarxa.
3. Comprovar l'adreça IP del gateway.
4. Connectar-se per SSH amb clau pública:

```bash
ssh -i <ruta_clau_privada> sergiocana@10.11.2.160