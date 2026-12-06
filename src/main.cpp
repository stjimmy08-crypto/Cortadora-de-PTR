/*
  CORTADORA DE PERFILES - Posicionador X (avance mm) / Y (rotación °)
  WEMOS D1 R32 (ESP32) + CNC Shield V3

  Librerías locales (carpeta lib/):
    CorteSettings : pines y parámetros persistentes
    CorteMotion   : motores, homing y protección de recorrido
    CorteNet      : WiFi (estación o punto de acceso) + mDNS
    CorteWeb      : servidor HTTP/API; la página está en data/index.html
*/
#include <Arduino.h>
#include <CorteSettings.h>
#include <CorteMotion.h>
#include <CorteNet.h>
#include <CorteWeb.h>

// ============ VALORES INICIALES DE WIFI (primer arranque) ============
// Luego se cambian desde la web: Configuración -> WiFi (quedan guardados).
static const char* WIFI_SSID = "TU_RED_WIFI";
static const char* WIFI_PASS = "TU_CLAVE_WIFI";
static const char* HOSTNAME  = "cortadora";       // http://cortadora.local
// Red propia si no logra conectarse a la anterior:
static const char* AP_SSID   = "CortePerfiles";
static const char* AP_PASS   = "12345678";
// ===================================================================

void setup() {
  Serial.begin(115200);
  cfg.load();          // 1) parámetros guardados
  Motion::begin();     // 2) motores + finales de carrera (tarea núcleo 1)
  Net::begin(WIFI_SSID, WIFI_PASS, HOSTNAME, AP_SSID, AP_PASS);   // 3) red
  Web::begin();        // 4) servidor web (tarea núcleo 0)
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));   // todo el trabajo se hace en las tareas
}
