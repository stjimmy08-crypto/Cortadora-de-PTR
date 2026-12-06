#include "CorteNet.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>

namespace Net {
namespace {
String gSsid, gPass, gHost, gApSsid;
bool   gAp = false;
}

String jsonEscape(const String& s) {
  String o;
  o.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) o += ' ';
    else o += c;
  }
  return o;
}

bool validHostname(const String& h) {
  if (h.length() < 1 || h.length() > 32) return false;
  for (size_t i = 0; i < h.length(); i++) {
    char c = h[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
    if (!ok) return false;
  }
  return h[0] != '-' && h[h.length() - 1] != '-';
}

bool begin(const char* defSsid, const char* defPass, const char* defHost,
           const char* apSsid, const char* apPass, uint32_t timeoutMs) {
  Preferences p;
  p.begin("wifi", false);
  gSsid = p.getString("ssid", defSsid);
  gPass = p.getString("pass", defPass);
  gHost = p.getString("host", defHost);
  p.end();
  gApSsid = apSsid;

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);              // sin ahorro de energía: evita que deje de responder
  WiFi.setHostname(gHost.c_str());
  WiFi.setAutoReconnect(true);
  WiFi.begin(gSsid.c_str(), gPass.c_str());

  Serial.print("Conectando a WiFi");
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) {
    delay(300);
    Serial.print(".");
  }

  gAp = (WiFi.status() != WL_CONNECTED);
  if (!gAp) {
    Serial.println("\nConectado a '" + gSsid + "'. IP: " + WiFi.localIP().toString());
    WiFi.setSleep(false);
  } else {
    Serial.println("\nSin WiFi: creando punto de acceso '" + gApSsid + "'");
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
    WiFi.mode(WIFI_AP_STA);          // AP + STA: permite buscar redes desde la web
    WiFi.softAP(apSsid, apPass);
    WiFi.setSleep(false);
    Serial.println("IP del AP: " + WiFi.softAPIP().toString());
  }

  if (MDNS.begin(gHost.c_str())) {
    Serial.println("mDNS: http://" + gHost + ".local");
  }
  return !gAp;
}

bool   isAp()  { return gAp; }
String ip()    { return gAp ? WiFi.softAPIP().toString() : WiFi.localIP().toString(); }
int    rssi()  { return gAp ? 0 : WiFi.RSSI(); }
String ssid()  { return gSsid; }
String host()  { return gHost; }
String apSsid() { return gApSsid; }
bool   hasPassword() { return gPass.length() > 0; }

void save(const String& ssid, const String& pass, const String& host) {
  String newPass = (pass.length() == 0 && ssid == gSsid) ? gPass : pass;
  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", ssid);
  p.putString("pass", newPass);
  p.putString("host", host);
  p.end();
}

String scan() {
  int n = WiFi.scanNetworks(false, false);      // bloqueante (unos segundos)
  String j = "[";
  bool first = true;
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    if (s.length() == 0) continue;              // redes ocultas
    bool dup = false;
    for (int k = 0; k < i; k++) if (WiFi.SSID(k) == s) { dup = true; break; }
    if (dup) continue;
    if (!first) j += ',';
    first = false;
    j += "{\"ssid\":\"";
    j += jsonEscape(s);
    j += "\",\"rssi\":";
    j += String(WiFi.RSSI(i));
    j += ",\"open\":";
    j += (WiFi.encryptionType(i) == WIFI_AUTH_OPEN) ? "true" : "false";
    j += "}";
  }
  WiFi.scanDelete();
  j += "]";
  return j;
}

void maintain(bool (*canRestart)()) {
  static uint32_t lastCheck = 0, offSince = 0, lastTry = 0;
  static bool wasDown = false;
  uint32_t now = millis();
  if (now - lastCheck < 10000) return;
  lastCheck = now;

  // ---- Modo AP de respaldo: volver a la red cuando reaparezca ----
  if (gAp) {
    int clients = WiFi.softAPgetStationNum();
    if (WiFi.status() == WL_CONNECTED) {
      if (clients == 0) {
        Serial.println("Red WiFi disponible de nuevo: cambiando a modo estacion");
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);
        WiFi.setSleep(false);
        gAp = false;
        MDNS.end();
        MDNS.begin(gHost.c_str());
      } else {
        WiFi.disconnect();               // hay alguien configurando: no cortar el AP
      }
    } else if (clients == 0 && gSsid.length() && now - lastTry > 60000UL) {
      lastTry = now;
      WiFi.begin(gSsid.c_str(), gPass.c_str());   // un intento cada minuto
    }
    return;
  }

  // ---- Modo estación: vigilar la conexión ----
  if (WiFi.status() == WL_CONNECTED) {
    if (wasDown) {
      wasDown = false;
      WiFi.setSleep(false);
      MDNS.end();
      MDNS.begin(gHost.c_str());
      Serial.println("WiFi recuperado. IP: " + WiFi.localIP().toString());
    }
    return;
  }

  if (!wasDown) {
    wasDown = true;
    offSince = now;
    Serial.println("WiFi perdido, reintentando...");
  }
  WiFi.disconnect();
  WiFi.begin(gSsid.c_str(), gPass.c_str());

  if (now - offSince > 300000UL && canRestart && canRestart()) {
    Serial.println("Sin WiFi durante 5 min: reiniciando");
    delay(200);
    ESP.restart();                       // al arrancar, si sigue sin red, abre el AP
  }
}

}  // namespace Net
