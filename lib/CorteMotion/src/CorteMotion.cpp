#include "CorteMotion.h"
#include <AccelStepper.h>
#include <CorteSettings.h>

namespace Motion {
namespace {

constexpr float    MAX_STEP_RATE = 25000.0f;   // pasos/s máximos permitidos
constexpr uint32_t DEBOUNCE_US   = 2000;       // filtro de rebote de los finales

// ----------------------------------------------------------------------------
//  Comandos hacia la tarea
// ----------------------------------------------------------------------------
enum CmdType : uint8_t {
  CMD_MOVE, CMD_STOP, CMD_ESTOP, CMD_ZERO, CMD_ENABLE, CMD_CONFIG, CMD_HOME, CMD_CLEAR
};

struct Cmd {
  CmdType t;
  bool hasX, hasY, relX, relY;
  long x, y;
  bool flag;
  uint8_t mask;
};

// Estado visible desde otras tareas (protegido por spinlock)
struct Snap {
  long px = 0, py = 0, tx = 0, ty = 0;
  bool moving = false, homing = false, enabled = true;
  bool homedX = false, homedY = false, endX = false, endY = false;
  uint8_t alarmCode = ALARM_NONE;
};

AccelStepper sx(AccelStepper::DRIVER, Pins::X_STEP, Pins::X_DIR);
AccelStepper sy(AccelStepper::DRIVER, Pins::Y_STEP, Pins::Y_DIR);

QueueHandle_t cmdQueue;
portMUX_TYPE  mux = portMUX_INITIALIZER_UNLOCKED;
Snap          snap;

// Estado privado de la tarea
bool    motorsOn = true;
bool    homedX = false, homedY = false;
uint8_t curAlarm = ALARM_NONE;
float   lastStepsMm = 0, lastStepsDeg = 0;

// ----------------------------------------------------------------------------
//  Finales de carrera con filtro de rebote
// ----------------------------------------------------------------------------
struct Endstop {
  uint8_t  pin = 0;
  bool     raw = false, stable = false;
  uint32_t t = 0;

  bool read() const { return (digitalRead(pin) == LOW) != cfg.invEndstop; }

  void begin(uint8_t p) {
    pin = p;
    pinMode(pin, INPUT_PULLUP);
    raw = stable = read();
    t = micros();
  }

  void update() {
    bool r = read();
    uint32_t now = micros();
    if (r != raw) { raw = r; t = now; }
    else if (raw != stable && (now - t) >= DEBOUNCE_US) stable = raw;
  }
};

Endstop esX, esY;

// ----------------------------------------------------------------------------
//  Utilidades
// ----------------------------------------------------------------------------
inline long  stepsOf(float units, float spu) { return lroundf(units * spu); }
inline float rateOf(float unitsPerS, float spu) {
  return constrain(unitsPerS * spu, 1.0f, MAX_STEP_RATE);
}

void setEnable(bool on) {
  motorsOn = on;
  bool level = on ? (cfg.invEn ? HIGH : LOW) : (cfg.invEn ? LOW : HIGH);
  digitalWrite(Pins::EN, level);
}

void applyConfig() {
  sx.setMaxSpeed(rateOf(cfg.vX, cfg.stepsMm));
  sy.setMaxSpeed(rateOf(cfg.vY, cfg.stepsDeg));
  sx.setAcceleration(max(1.0f, cfg.aX * cfg.stepsMm));
  sy.setAcceleration(max(1.0f, cfg.aY * cfg.stepsDeg));
  sx.setPinsInverted(cfg.invX, false, false);
  sy.setPinsInverted(cfg.invY, false, false);
  setEnable(motorsOn);
}

// Parámetros de homing de un eje (0 = X, 1 = Y)
struct Axis {
  AccelStepper* s;
  Endstop*      es;
  bool          dirPos;
  float         spu;                  // pasos por unidad
  float         fast, slow, backoff, offset, travel;
  bool*         homed;
  uint8_t       failAlarm;
};

Axis axisOf(int a) {
  if (a == 0)
    return { &sx, &esX, cfg.homeDirPosX, cfg.stepsMm,
             cfg.homeFastX, cfg.homeSlowX, cfg.backoffX, cfg.offsetX,
             (cfg.maxX - cfg.minX) * 1.2f + 50.0f, &homedX, ALARM_HOME_X };
  return { &sy, &esY, cfg.homeDirPosY, cfg.stepsDeg,
           cfg.homeFastY, cfg.homeSlowY, cfg.backoffY, cfg.offsetY,
           400.0f, &homedY, ALARM_HOME_Y };
}

// ----------------------------------------------------------------------------
//  Homing (máquina de estados no bloqueante)
//
//  FAST    -> avanza rápido hacia el final de carrera
//  BACKOFF -> retrocede "backoff" al detectarlo
//  SLOW    -> vuelve a acercarse despacio (punto de referencia preciso)
//  RETRACT -> se retira "backoff"; la posición resultante vale "offset"
// ----------------------------------------------------------------------------
enum HState : uint8_t { H_IDLE, H_FAST, H_BACKOFF, H_SLOW, H_RETRACT };
HState  hst = H_IDLE;
int     hAxis = 0;
uint8_t hPending = 0;

void homeAbort() {
  hst = H_IDLE;
  hPending = 0;
  applyConfig();              // restaura velocidades normales
}

void homeFail(const Axis& a) {
  sx.setCurrentPosition(sx.currentPosition());
  sy.setCurrentPosition(sy.currentPosition());
  *a.homed = false;
  curAlarm = a.failAlarm;
  homeAbort();
}

void homeBegin(int ax) {
  Axis a = axisOf(ax);
  AccelStepper& s = *a.s;
  hAxis = ax;
  *a.homed = false;
  s.setCurrentPosition(s.currentPosition());     // detiene el eje

  if (a.es->stable) {                            // ya está pulsado: retirarse primero
    hst = H_BACKOFF;
    s.setMaxSpeed(rateOf(a.fast, a.spu));
    s.move((a.dirPos ? -1 : 1) * stepsOf(a.backoff, a.spu));
  } else {
    hst = H_FAST;
    s.setMaxSpeed(rateOf(a.fast, a.spu));
    s.move((a.dirPos ? 1 : -1) * stepsOf(a.travel, a.spu));
  }
}

void homeNext() {
  for (int ax = 0; ax < 2; ax++) {
    if (hPending & (1 << ax)) { homeBegin(ax); return; }
  }
  hst = H_IDLE;
}

void homeStep() {
  if (hst == H_IDLE) return;
  Axis a = axisOf(hAxis);
  AccelStepper& s = *a.s;
  const bool hit = a.es->stable;
  const int  away = a.dirPos ? -1 : 1;           // sentido que se aleja del final

  switch (hst) {
    case H_FAST:
      if (hit) {
        s.setCurrentPosition(s.currentPosition());
        hst = H_BACKOFF;
        s.move(away * stepsOf(a.backoff, a.spu));
      } else if (s.distanceToGo() == 0) {
        homeFail(a);                             // recorrió todo sin encontrarlo
      }
      break;

    case H_BACKOFF:
      if (s.distanceToGo() == 0) {
        if (hit) {
          homeFail(a);                           // sigue pulsado: cableado/lógica
        } else {
          hst = H_SLOW;
          s.setMaxSpeed(rateOf(a.slow, a.spu));
          s.move(-away * stepsOf(a.backoff * 2.0f + 1.0f, a.spu));
        }
      }
      break;

    case H_SLOW:
      if (hit) {
        s.setCurrentPosition(0);                 // referencia = punto de conmutación
        hst = H_RETRACT;
        s.setMaxSpeed(rateOf(a.fast, a.spu));
        s.move(away * stepsOf(a.backoff, a.spu));
      } else if (s.distanceToGo() == 0) {
        homeFail(a);
      }
      break;

    case H_RETRACT:
      if (s.distanceToGo() == 0) {
        s.setCurrentPosition(stepsOf(a.offset, a.spu));
        *a.homed = true;
        hPending &= ~(1 << hAxis);
        applyConfig();
        homeNext();
      }
      break;

    default: break;
  }
}

// El final de carrera de X también protege el recorrido en movimientos normales
void limitCheck() {
  if (hst != H_IDLE || !cfg.homeXEn || !esX.stable) return;
  long d = sx.distanceToGo();
  if (d != 0 && (cfg.homeDirPosX ? d > 0 : d < 0)) {
    sx.setCurrentPosition(sx.currentPosition());
    homedX = false;
    curAlarm = ALARM_ENDSTOP_X;
  }
}

// ----------------------------------------------------------------------------
//  Atención de comandos
// ----------------------------------------------------------------------------
void handleCmd(const Cmd& c) {
  switch (c.t) {
    case CMD_MOVE:
      if (hst != H_IDLE) break;
      if (c.hasX) sx.moveTo(c.relX ? sx.targetPosition() + c.x : c.x);
      if (c.hasY) sy.moveTo(c.relY ? sy.targetPosition() + c.y : c.y);
      break;

    case CMD_STOP:
      if (hst != H_IDLE) homeAbort();
      sx.stop(); sy.stop();
      break;

    case CMD_ESTOP:
      if (hst != H_IDLE) homeAbort();
      sx.setCurrentPosition(sx.currentPosition());
      sy.setCurrentPosition(sy.currentPosition());
      homedX = homedY = false;                  // pudo perder pasos
      break;

    case CMD_ZERO:
      if (c.x) { sx.setCurrentPosition(0); homedX = false; }
      if (c.y) { sy.setCurrentPosition(0); homedY = false; }
      break;

    case CMD_ENABLE:
      if (!c.flag) {                            // sin torque, la posición se pierde
        if (hst != H_IDLE) homeAbort();
        sx.setCurrentPosition(sx.currentPosition());
        sy.setCurrentPosition(sy.currentPosition());
        homedX = homedY = false;
      }
      setEnable(c.flag);
      break;

    case CMD_CONFIG:
      if (cfg.stepsMm != lastStepsMm || cfg.stepsDeg != lastStepsDeg) {
        homedX = homedY = false;                // cambió la escala: reposicionar
        lastStepsMm = cfg.stepsMm; lastStepsDeg = cfg.stepsDeg;
      }
      if (hst == H_IDLE) applyConfig();
      break;

    case CMD_HOME:
      if (hst != H_IDLE) break;
      hPending = c.mask;
      curAlarm = ALARM_NONE;
      homeNext();
      break;

    case CMD_CLEAR:
      curAlarm = ALARM_NONE;
      break;
  }
}

// ----------------------------------------------------------------------------
//  Tarea principal de movimiento (núcleo 1)
// ----------------------------------------------------------------------------
void motionTask(void*) {
  Cmd c;
  uint16_t n = 0;
  for (;;) {
    if (xQueueReceive(cmdQueue, &c, 0) == pdTRUE) handleCmd(c);

    esX.update();
    esY.update();
    limitCheck();
    homeStep();
    sx.run();
    sy.run();

    if ((++n & 0x1F) == 0) {
      Snap s;
      s.px = sx.currentPosition(); s.py = sy.currentPosition();
      s.tx = sx.targetPosition();  s.ty = sy.targetPosition();
      s.homing = (hst != H_IDLE);
      s.moving = s.homing || sx.distanceToGo() != 0 || sy.distanceToGo() != 0;
      s.enabled = motorsOn;
      s.homedX = homedX; s.homedY = homedY;
      s.endX = esX.stable; s.endY = esY.stable;
      s.alarmCode = curAlarm;
      portENTER_CRITICAL(&mux);
      snap = s;
      portEXIT_CRITICAL(&mux);
      if (!s.moving) vTaskDelay(1);             // en reposo cede CPU
    }
  }
}

Snap getSnap() {
  Snap s;
  portENTER_CRITICAL(&mux);
  s = snap;
  portEXIT_CRITICAL(&mux);
  return s;
}

void send(const Cmd& c) { xQueueSend(cmdQueue, &c, pdMS_TO_TICKS(50)); }

}  // namespace

// ----------------------------------------------------------------------------
//  API pública
// ----------------------------------------------------------------------------
void begin() {
  pinMode(Pins::EN, OUTPUT);
  esX.begin(Pins::X_END);
  esY.begin(Pins::Y_END);
  lastStepsMm = cfg.stepsMm;
  lastStepsDeg = cfg.stepsDeg;
  applyConfig();
  cmdQueue = xQueueCreate(16, sizeof(Cmd));
  xTaskCreatePinnedToCore(motionTask, "motion", 4096, nullptr, 2, nullptr, 1);
}

Status status() {
  Snap s = getSnap();
  Status r;
  r.x = s.px / cfg.stepsMm;
  r.y = s.py / cfg.stepsDeg;
  r.moving = s.moving; r.homing = s.homing; r.enabled = s.enabled;
  r.homedX = s.homedX; r.homedY = s.homedY;
  r.endX = s.endX; r.endY = s.endY;
  r.alarmCode = s.alarmCode;
  return r;
}

const char* alarmText(uint8_t code) {
  switch (code) {
    case ALARM_ENDSTOP_X: return "Final de carrera X activado. Repite el homing";
    case ALARM_HOME_X:    return "Homing X fallido: no se detecto el final de carrera";
    case ALARM_HOME_Y:    return "Homing Y fallido: no se detecto el final de carrera";
    default:              return "";
  }
}

String move(bool hasX, float x, bool relX, bool hasY, float y, bool relY, bool isCut) {
  if (!hasX && !hasY) return "Sin parametros de movimiento";
  Snap s = getSnap();
  if (!s.enabled) return "Motores desactivados";
  if (s.homing)   return "Homing en curso";
  if (isCut && cfg.requireHome &&
      ((cfg.homeXEn && !s.homedX) || (cfg.homeYEn && !s.homedY)))
    return "Haz el homing antes de posicionar el corte";

  Cmd c = {};
  c.t = CMD_MOVE;
  c.hasX = hasX; c.hasY = hasY; c.relX = relX; c.relY = relY;

  if (hasX) {
    float target = relX ? (s.tx / cfg.stepsMm + x) : x;
    if (target < cfg.minX - 0.001f || target > cfg.maxX + 0.001f)
      return "X fuera de limites (" + String(target, 1) + " mm)";
    c.x = stepsOf(x, cfg.stepsMm);
  }
  if (hasY) c.y = stepsOf(y, cfg.stepsDeg);
  send(c);
  return "";
}

String home(uint8_t mask) {
  Snap s = getSnap();
  if (!s.enabled) return "Motores desactivados";
  if (s.homing)   return "Homing en curso";
  if (!cfg.homeXEn) mask &= (uint8_t)~HOME_X;
  if (!cfg.homeYEn) mask &= (uint8_t)~HOME_Y;
  if (!mask) return "Homing deshabilitado en la configuracion";
  Cmd c = {};
  c.t = CMD_HOME; c.mask = mask;
  send(c);
  return "";
}

void stop()  { Cmd c = {}; c.t = CMD_STOP;  send(c); }
void estop() { Cmd c = {}; c.t = CMD_ESTOP; send(c); }
void zero(bool x, bool y) { Cmd c = {}; c.t = CMD_ZERO; c.x = x; c.y = y; send(c); }
void enable(bool on) { Cmd c = {}; c.t = CMD_ENABLE; c.flag = on; send(c); }
void clearAlarm()    { Cmd c = {}; c.t = CMD_CLEAR; send(c); }
void configChanged() { Cmd c = {}; c.t = CMD_CONFIG; send(c); }

}  // namespace Motion
