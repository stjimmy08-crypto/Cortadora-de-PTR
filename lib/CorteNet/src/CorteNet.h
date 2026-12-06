#pragma once
/*
  CorteNet
  Conecta a la red WiFi local (modo estación) usando las credenciales guardadas
  en memoria (NVS). Si todavía no hay ninguna guardada usa los valores iniciales
  que se pasan a begin(). Si no logra conectarse, crea un punto de acceso propio
  para poder configurar la máquina desde el móvil. Registra el nombre mDNS.
*/
#include <Arduino.h>

namespace Net {

// Devuelve true si quedó conectado a la red (STA), false si abrió el AP.
bool begin(const char* defSsid, const char* defPass, const char* defHost,
           const char* apSsid, const char* apPass, uint32_t timeoutMs = 15000);

bool   isAp();
String ip();
int    rssi();                 // dBm (0 si está en modo AP)

String ssid();                 // red configurada
String host();                 // nombre mDNS
String apSsid();               // nombre del punto de acceso de respaldo
bool   hasPassword();          // la clave nunca se devuelve a la web

// Guarda credenciales. Clave vacía + mismo SSID = conservar la clave actual.
// Se aplican al reiniciar.
void save(const String& ssid, const String& pass, const String& host);

// Supervisión: llamar con frecuencia (se limita sola a una revisión cada 10 s).
//  - Si se pierde el WiFi, reintenta la conexión y re-anuncia mDNS al volver.
//  - Si arrancó en modo AP, vuelve a la red cuando esta reaparece (sin clientes en el AP).
//  - Tras 5 min sin red, reinicia si canRestart() devuelve true.
void maintain(bool (*canRestart)() = nullptr);

bool   validHostname(const String& h);
String scan();                 // JSON: [{"ssid":..,"rssi":..,"open":..}, ...]  (bloqueante)
String jsonEscape(const String& s);

}  // namespace Net
