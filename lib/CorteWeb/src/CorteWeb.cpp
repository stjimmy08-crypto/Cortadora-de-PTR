#include "CorteWeb.h"
#include <WebServer.h>
#include <LittleFS.h>
#include <CorteSettings.h>
#include <CorteMotion.h>
#include <CorteNet.h>

namespace Web {
namespace {

WebServer server(80);
bool fsOk = false;

const char* const FALLBACK_HTML =
  "<!DOCTYPE html><html lang='es'><head><meta charset='utf-8'>"
  "<meta name='viewport' content='width=device-width,initial-scale=1'>"
  "<title>Cortadora</title></head><body style='font-family:sans-serif;padding:20px'>"
  "<h2>Falta la pagina web</h2>"
  "<p>No se encontro <code>/index.html</code> en la memoria LittleFS.</p>"
  "<p>Sube la carpeta <code>data/</code> con:<br><code>pio run -t uploadfs</code></p>"
  "</body></html>";

// ------------------------------ utilidades ------------------------------
void sendJson(const String& s) { server.send(200, "application/json; charset=utf-8", s); }
void sendOk()                  { sendJson("{\"ok\":true}"); }
void sendErr(const String& m)  { sendJson("{\"ok\":false,\"error\":\"" + m + "\"}"); }
void sendResult(const String& err) { if (err.length()) sendErr(err); else sendOk(); }

const char* tf(bool b) { return b ? "true" : "false"; }

void argF(const char* k, float& v, float lo, float hi) {
  if (server.hasArg(k)) v = constrain(server.arg(k).toFloat(), lo, hi);
}
void argB(const char* k, bool& v) {
  if (server.hasArg(k)) v = (server.arg(k) == "1");
}
void addF(String& s, const char* k, float v) { s += ",\""; s += k; s += "\":"; s += String(v, 4); }
void addB(String& s, const char* k, bool v)  { s += ",\""; s += k; s += "\":"; s += tf(v); }

// ------------------------------ manejadores -----------------------------
void handleRoot() {
  if (fsOk) {
    File f = LittleFS.open("/index.html", "r");
    if (f) {
      server.streamFile(f, "text/html; charset=utf-8");
      f.close();
      return;
    }
  }
  server.send(200, "text/html; charset=utf-8", FALLBACK_HTML);
}

void handleStatus() {
  Motion::Status s = Motion::status();
  String j;
  j.reserve(400);
  j = "{\"ok\":true";
  j += ",\"x\":" + String(s.x, 3);
  j += ",\"y\":" + String(s.y, 3);
  j += ",\"moving\":";  j += tf(s.moving);
  j += ",\"homing\":";  j += tf(s.homing);
  j += ",\"en\":";      j += tf(s.enabled);
  j += ",\"homedX\":";  j += tf(s.homedX);
  j += ",\"homedY\":";  j += tf(s.homedY);
  j += ",\"endX\":";    j += tf(s.endX);
  j += ",\"endY\":";    j += tf(s.endY);
  j += ",\"alarm\":\""; j += Motion::alarmText(s.alarmCode); j += "\"";
  j += ",\"ip\":\"";    j += Net::ip(); j += "\"";
  j += ",\"heap\":";    j += String((long)ESP.getFreeHeap());
  j += ",\"up\":";      j += String((long)(millis() / 1000));
  j += "}";
  sendJson(j);
}

void handleMove() {
  bool hx = server.hasArg("x"), hy = server.hasArg("y");
  sendResult(Motion::move(hx, server.arg("x").toFloat(), server.arg("rx") == "1",
                          hy, server.arg("y").toFloat(), server.arg("ry") == "1",
                          server.arg("cut") == "1"));
}

void handleHome() {
  String a = server.arg("axis");
  uint8_t mask = 0;
  if (a == "x" || a == "xy") mask |= Motion::HOME_X;
  if (a == "y" || a == "xy") mask |= Motion::HOME_Y;
  if (!mask) { sendErr("Eje invalido"); return; }
  sendResult(Motion::home(mask));
}

void handleStop()  { Motion::stop();       sendOk(); }
void handleEstop() { Motion::estop();      sendOk(); }
void handleClear() { Motion::clearAlarm(); sendOk(); }

void handleZero() {
  Motion::Status s = Motion::status();
  if (s.moving) { sendErr("Deten el movimiento primero"); return; }
  String a = server.arg("axis");
  Motion::zero(a == "x" || a == "xy", a == "y" || a == "xy");
  sendOk();
}

void handleEnable() {
  Motion::enable(server.arg("on") == "1");
  sendOk();
}

void handleConfig() {
  if (server.args() > 0) {
    if (Motion::status().homing) { sendErr("No se puede configurar durante el homing"); return; }
    // Movimiento
    argF("stepsMm", cfg.stepsMm, 0.001f, 1e6f);
    argF("stepsDeg", cfg.stepsDeg, 0.001f, 1e6f);
    argF("vX", cfg.vX, 0.1f, 1e5f);   argF("aX", cfg.aX, 0.1f, 1e6f);
    argF("vY", cfg.vY, 0.1f, 1e5f);   argF("aY", cfg.aY, 0.1f, 1e6f);
    argF("minX", cfg.minX, -1e6f, 1e6f);
    argF("maxX", cfg.maxX, -1e6f, 1e6f);
    argB("invX", cfg.invX); argB("invY", cfg.invY); argB("invEn", cfg.invEn);
    // Homing
    argB("homeXEn", cfg.homeXEn);         argB("homeYEn", cfg.homeYEn);
    argB("homeDirPosX", cfg.homeDirPosX); argB("homeDirPosY", cfg.homeDirPosY);
    argB("invEndstop", cfg.invEndstop);   argB("requireHome", cfg.requireHome);
    argF("homeFastX", cfg.homeFastX, 0.1f, 1e5f); argF("homeSlowX", cfg.homeSlowX, 0.1f, 1e5f);
    argF("backoffX", cfg.backoffX, 0.0f, 1e4f);   argF("offsetX", cfg.offsetX, -1e6f, 1e6f);
    argF("homeFastY", cfg.homeFastY, 0.1f, 1e5f); argF("homeSlowY", cfg.homeSlowY, 0.1f, 1e5f);
    argF("backoffY", cfg.backoffY, 0.0f, 1e4f);   argF("offsetY", cfg.offsetY, -1e6f, 1e6f);
    cfg.save();
    Motion::configChanged();
    sendOk();
    return;
  }

  String j = "{\"ok\":true";
  addF(j, "stepsMm", cfg.stepsMm); addF(j, "stepsDeg", cfg.stepsDeg);
  addF(j, "vX", cfg.vX); addF(j, "aX", cfg.aX);
  addF(j, "vY", cfg.vY); addF(j, "aY", cfg.aY);
  addF(j, "minX", cfg.minX); addF(j, "maxX", cfg.maxX);
  addB(j, "invX", cfg.invX); addB(j, "invY", cfg.invY); addB(j, "invEn", cfg.invEn);
  addB(j, "homeXEn", cfg.homeXEn);         addB(j, "homeYEn", cfg.homeYEn);
  addB(j, "homeDirPosX", cfg.homeDirPosX); addB(j, "homeDirPosY", cfg.homeDirPosY);
  addB(j, "invEndstop", cfg.invEndstop);   addB(j, "requireHome", cfg.requireHome);
  addF(j, "homeFastX", cfg.homeFastX); addF(j, "homeSlowX", cfg.homeSlowX);
  addF(j, "backoffX", cfg.backoffX);   addF(j, "offsetX", cfg.offsetX);
  addF(j, "homeFastY", cfg.homeFastY); addF(j, "homeSlowY", cfg.homeSlowY);
  addF(j, "backoffY", cfg.backoffY);   addF(j, "offsetY", cfg.offsetY);
  j += "}";
  sendJson(j);
}

// ------------------------------ WiFi ------------------------------------
uint32_t rebootAt = 0;     // != 0: reiniciar cuando millis() llegue a este valor

void handleWifi() {
  if (server.method() == HTTP_POST) {
    String ssid = server.arg("ssid"), pass = server.arg("pass"), host = server.arg("host");
    ssid.trim();
    host.trim();
    if (ssid.length() == 0 || ssid.length() > 32) { sendErr("Nombre de red invalido (1 a 32 caracteres)"); return; }
    if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 63)) { sendErr("La clave debe tener entre 8 y 63 caracteres"); return; }
    if (!Net::validHostname(host)) { sendErr("Nombre mDNS invalido: usa letras, numeros y guiones (max. 32)"); return; }
    if (Motion::status().moving) { sendErr("Deten el movimiento antes de cambiar el WiFi"); return; }
    Net::save(ssid, pass, host);
    rebootAt = millis() + 1500;            // da tiempo a enviar la respuesta
    if (rebootAt == 0) rebootAt = 1;
    sendOk();
    return;
  }

  String j = "{\"ok\":true,\"ssid\":\"";
  j += Net::jsonEscape(Net::ssid());
  j += "\",\"host\":\"";   j += Net::jsonEscape(Net::host());
  j += "\",\"apSsid\":\""; j += Net::jsonEscape(Net::apSsid());
  j += "\",\"hasPass\":";  j += tf(Net::hasPassword());
  j += ",\"mode\":\"";      j += Net::isAp() ? "AP" : "STA";
  j += "\",\"ip\":\"";     j += Net::ip();
  j += "\",\"rssi\":";     j += String(Net::rssi());
  j += "}";
  sendJson(j);
}

void handleWifiScan() {
  sendJson("{\"ok\":true,\"nets\":" + Net::scan() + "}");
}

bool motorsIdle() { return !Motion::status().moving; }

void webTask(void*) {
  for (;;) {
    server.handleClient();
    Net::maintain(motorsIdle);     // vigila el WiFi
    if (rebootAt != 0 && (int32_t)(millis() - rebootAt) >= 0) ESP.restart();
    vTaskDelay(2);
  }
}

}  // namespace

void begin() {
  fsOk = LittleFS.begin(false);
  Serial.println(fsOk ? "LittleFS montado" : "LittleFS no disponible (sube data/ con uploadfs)");

  server.on("/",           HTTP_GET, handleRoot);
  server.on("/api/status", handleStatus);
  server.on("/api/move",   handleMove);
  server.on("/api/home",   handleHome);
  server.on("/api/stop",   handleStop);
  server.on("/api/estop",  handleEstop);
  server.on("/api/clear",  handleClear);
  server.on("/api/zero",   handleZero);
  server.on("/api/enable", handleEnable);
  server.on("/api/config", handleConfig);
  server.on("/api/wifi",      handleWifi);        // GET: lee · POST: guarda y reinicia
  server.on("/api/wifi/scan", handleWifiScan);
  server.begin();

  xTaskCreatePinnedToCore(webTask, "web", 8192, nullptr, 1, nullptr, 0);
}

}  // namespace Web
