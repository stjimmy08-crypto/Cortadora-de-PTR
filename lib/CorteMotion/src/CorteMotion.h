#pragma once
/*
  CorteMotion
  Control de los dos motores (X lineal en mm, Y rotación en grados), homing con
  finales de carrera y protección de fin de recorrido.

  Toda la lógica de pasos corre en una tarea propia (núcleo 1). Las funciones de
  este espacio de nombres son seguras de llamar desde cualquier tarea: envían
  comandos por una cola y leen un "snapshot" del estado.
*/
#include <Arduino.h>

namespace Motion {

constexpr uint8_t HOME_X   = 1;
constexpr uint8_t HOME_Y   = 2;
constexpr uint8_t HOME_ALL = HOME_X | HOME_Y;

enum Alarm : uint8_t {
  ALARM_NONE = 0,
  ALARM_ENDSTOP_X,   // X llegó al final de carrera durante un movimiento normal
  ALARM_HOME_X,      // homing de X falló
  ALARM_HOME_Y       // homing de Y falló
};

struct Status {
  float x, y;                       // mm, grados
  bool  moving, homing, enabled;
  bool  homedX, homedY;             // ejes referenciados
  bool  endX, endY;                 // estado (filtrado) de los finales de carrera
  uint8_t alarmCode;
};

void begin();                       // requiere cfg.load() previo
Status status();
const char* alarmText(uint8_t code);

// Las funciones que pueden ser rechazadas devuelven "" si todo OK, o el motivo.
String move(bool hasX, float x, bool relX,
            bool hasY, float y, bool relY,
            bool isCut = false);
String home(uint8_t mask = HOME_ALL);

void stop();                        // parada con rampa
void estop();                       // parada inmediata (invalida el homing)
void zero(bool x, bool y);          // fija 0 en la posición actual (invalida el homing)
void enable(bool on);               // motores ON/OFF (OFF invalida el homing)
void clearAlarm();
void configChanged();               // llamar tras modificar cfg

}  // namespace Motion
