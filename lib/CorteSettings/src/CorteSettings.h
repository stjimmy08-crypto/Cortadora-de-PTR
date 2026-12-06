#pragma once
/*
  CorteSettings
  - Mapa de pines (CNC Shield V3 -> GPIO del WEMOS D1 R32)
  - Parámetros de la máquina, guardados en memoria no volátil (NVS)
*/
#include <Arduino.h>

namespace Pins {
  // Correspondencia CNC Shield V3 -> D1 R32
  constexpr uint8_t EN     = 12;   // D8
  constexpr uint8_t X_STEP = 26;   // D2
  constexpr uint8_t X_DIR  = 16;   // D5
  constexpr uint8_t Y_STEP = 25;   // D3
  constexpr uint8_t Y_DIR  = 27;   // D6
  // Finales de carrera (cabeceras X+/Y+ de la shield)
  constexpr uint8_t X_END  = 13;   // D9
  constexpr uint8_t Y_END  = 5;    // D10
}

struct Settings {
  // ---- Movimiento ----
  float stepsMm  = 80.0f;     // pasos por mm   (eje X)
  float stepsDeg = 8.8889f;   // pasos por grado (eje Y)
  float vX = 50.0f;           // mm/s
  float aX = 200.0f;          // mm/s²
  float vY = 90.0f;           // °/s
  float aY = 180.0f;          // °/s²
  float minX = 0.0f;          // límite software (mm)
  float maxX = 3000.0f;       // límite software (mm)
  bool  invX  = false;
  bool  invY  = false;
  bool  invEn = false;        // false: ENABLE activo en LOW (A4988/DRV8825)

  // ---- Homing ----
  bool  homeXEn = true;       // el eje X tiene final de carrera
  bool  homeYEn = true;       // el eje Y tiene sensor/final de carrera de referencia
  bool  homeDirPosX = false;  // true: el final de carrera de X está en el extremo +
  bool  homeDirPosY = false;
  bool  invEndstop = false;   // false: activo en LOW (NO a GND). true: NC a GND
  float homeFastX = 20.0f;    // mm/s  (aproximación rápida)
  float homeSlowX = 3.0f;     // mm/s  (aproximación lenta, precisa)
  float backoffX  = 3.0f;     // mm    (retroceso)
  float offsetX   = 0.0f;     // mm    (valor de X al terminar el homing)
  float homeFastY = 30.0f;    // °/s
  float homeSlowY = 5.0f;     // °/s
  float backoffY  = 5.0f;     // °
  float offsetY   = 0.0f;     // °
  bool  requireHome = false;  // exigir homing antes de posicionar un corte

  void load();
  void save();
};

extern Settings cfg;
