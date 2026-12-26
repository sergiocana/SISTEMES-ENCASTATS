#pragma once
// OTA "pull": cada node es baixa ell mateix el .bin de la Raspberry per HTTP i en comprova l'MD5.
// Cap ESP32 obre cap port. El resultat es desa a NVS i s'informa després del reinici.
#include <HTTPClient.h>
#include <Update.h>
#include <Preferences.h>

enum EstatOta : uint8_t { OTA_REBUDA = 1, OTA_BAIXANT, OTA_ERR_WIFI, OTA_ERR_HTTP, OTA_ERR_UPDATE, OTA_FET, OTA_JA };

inline const char* nomEstatOta(uint8_t e) {
  static const char* n[] = {"?", "rebuda", "baixant", "error_wifi", "error_http", "error_update", "fet", "ja_actualitzat"};
  return e < 8 ? n[e] : "?";
}

inline void desaOta(uint32_t id, uint8_t res) {
  Preferences p;
  p.begin("ota", false);
  p.putUInt("id", id);
  p.putUChar("res", res);
  p.end();
}

// Resultat de l'última OTA (un sol cop: després s'esborra)
inline bool llegeixOta(uint32_t& id, uint8_t& res) {
  Preferences p;
  p.begin("ota", false);
  id = p.getUInt("id", 0);
  res = p.getUChar("res", 0);
  p.clear();
  p.end();
  return res;
}

// Necessita la WiFi connectada. No torna: desa el resultat i reinicia.
inline void instalaOta(uint32_t id, const char* url, const char* md5) {
  HTTPClient http;
  uint8_t res = OTA_ERR_HTTP;
  if (http.begin(url) && http.GET() == HTTP_CODE_OK) {
    int len = http.getSize();
    res = OTA_ERR_UPDATE;
    if (Update.begin(len > 0 ? len : UPDATE_SIZE_UNKNOWN) && Update.setMD5(md5) &&
        Update.writeStream(*http.getStreamPtr()) > 0 && Update.end(true))
      res = OTA_FET;
    else
      Update.abort();
  }
  http.end();
  Serial.printf("[OTA] %s\n", nomEstatOta(res));
  desaOta(id, res);
  delay(200);
  ESP.restart();
}
