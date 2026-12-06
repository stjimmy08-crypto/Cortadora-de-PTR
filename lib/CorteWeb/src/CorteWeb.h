#pragma once
/*
  CorteWeb
  Servidor HTTP con API REST sencilla. La página se sirve desde LittleFS
  (archivo /index.html, carpeta data/ del proyecto), así se puede editar sin
  recompilar el firmware.

  Endpoints:
    GET /                 página web
    GET /api/status       estado (posición, homing, finales, alarma)
    GET /api/move         x, y, rx, ry, cut
    GET /api/home         axis = x | y | xy
    GET /api/stop | /api/estop | /api/clear
    GET /api/zero         axis = x | y | xy
    GET /api/enable       on = 0 | 1
    GET /api/config       sin parámetros: lee; con parámetros: guarda
    GET /api/wifi         estado y red configurada (nunca devuelve la clave)
    POST /api/wifi        ssid, pass, host: guarda y reinicia la placa
    GET /api/wifi/scan    redes disponibles
*/
#include <Arduino.h>

namespace Web {

void begin();   // monta LittleFS, registra rutas y lanza la tarea del servidor

}  // namespace Web
