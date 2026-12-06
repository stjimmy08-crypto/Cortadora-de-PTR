# Cortadora de perfiles — posicionador X/Y con ESP32

Firmware y página web para posicionar perfiles tubulares rectangulares antes del corte:

- **Eje X**: avance lineal en milímetros.
- **Eje Y**: base giratoria en grados.

Hardware: **WEMOS D1 R32 (ESP32)** + **CNC Shield V3** + drivers A4988/DRV8825 + motores NEMA 23.

## Funciones

- Interfaz web (se sirve desde la propia ESP32): Jog con dial circular y valores personalizados, lista de cortes (longitud y ángulo) y configuración.
- Homing con finales de carrera, protección de recorrido en X y alarmas.
- Configuración persistente: pasos/mm, pasos/°, velocidades, aceleraciones, límites, sentidos y WiFi.
- WiFi en modo estación; si no conecta, crea el punto de acceso `CortePerfiles`.

## Estructura

```
platformio.ini
src/main.cpp            arranque
data/index.html         página web (LittleFS)
lib/CorteSettings/      pines y parámetros guardados
lib/CorteMotion/        motores, homing y protección de recorrido
lib/CorteNet/           WiFi, mDNS y supervisión de la conexión
lib/CorteWeb/           servidor HTTP y API
```

## Pines (CNC Shield V3 → GPIO del D1 R32)

| Función | Pin shield | GPIO |
|---|---|---|
| EN | D8 | 12 |
| X STEP / DIR | D2 / D5 | 26 / 16 |
| Y STEP / DIR | D3 / D6 | 25 / 27 |
| Final de carrera X | D9 | 13 |
| Final de carrera Y | D10 | 5 |

Finales de carrera entre la señal (S) y GND. No conectar sensores alimentados a 5 V.

## Compilar y subir (PlatformIO)

```
pio run -t upload      # firmware
pio run -t uploadfs    # página web (carpeta data/)
pio device monitor     # muestra la IP
```

Tras cambiar solo `data/index.html` basta con `uploadfs`.

## Primer uso

1. Si no hay red configurada, conéctate a `CortePerfiles` (clave `12345678`) y abre `http://192.168.4.1`.
2. En **Configuración → WiFi** elige tu red y guarda; la placa se reinicia.
3. Ajusta pasos/mm y pasos/° según tu mecánica y haz el homing desde las esquinas del dial.

## Seguridad

- La web no tiene autenticación: cualquiera en la red puede mover los motores.
- Añade un paro de emergencia físico que corte la alimentación de los motores.
- Los límites de X son por software; el final de carrera de X actúa como protección adicional.
- No subas a este repositorio credenciales WiFi reales.
