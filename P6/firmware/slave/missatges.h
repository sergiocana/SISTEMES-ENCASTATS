#pragma once
#include <stdint.h>

enum Tipus : uint8_t { TELEMETRIA = 1, HOLA, CONFIG, ALARMA, ACK, OTA_OFERTA, OTA_ESTAT };
enum Causa : uint8_t { CAUSA_T = 1, CAUSA_H = 2, CAUSA_ROSADA = 4 };

struct __attribute__((packed)) Cap { uint8_t tipus; uint8_t node; uint16_t seq; };

struct __attribute__((packed)) MsgTelemetria { Cap c; float t, h; };
struct __attribute__((packed)) MsgHola       { Cap c; char versio[12]; uint32_t idConfig; };
struct __attribute__((packed)) MsgConfig     { Cap c; uint32_t id; char nom[16]; uint16_t periode; uint8_t transmissio; };
struct __attribute__((packed)) MsgAlarma     { Cap c; uint32_t id; uint8_t estat; uint8_t causes; };
struct __attribute__((packed)) MsgAck        { Cap c; uint32_t id; uint8_t tipusConfirmat; uint8_t ok; };
struct __attribute__((packed)) MsgOtaOferta  { Cap c; uint32_t id; char versio[12]; char url[96]; char md5[33]; };
struct __attribute__((packed)) MsgOtaEstat   { Cap c; uint32_t id; uint8_t estat; char versio[12]; };

static_assert(sizeof(MsgTelemetria) == 12 && sizeof(MsgHola) == 20 && sizeof(MsgConfig) == 27 &&
              sizeof(MsgAlarma) == 10 && sizeof(MsgAck) == 10 && sizeof(MsgOtaOferta) == 149 &&
              sizeof(MsgOtaEstat) == 21, "mida de missatge incorrecta");
