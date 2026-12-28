# Firmware — arquitectura, compilación y carga

Firmware de la estación exterior, escrito desde cero en **Arduino C++ (ESP32)**
y acoplado a la arquitectura de `sonda_estratos_v3`. Diseñado para una
instalación remota que nadie visita en días: **no puede quedar colgada** y debe
poder diagnosticarse y reconfigurarse sin cable.

---

## 1. Toolchain

| Componente | Versión |
|---|---|
| Placa | ESP32 Dev Module (`esp32:esp32:esp32`) |
| Partition scheme | `Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)` |
| ESP32 core | 3.3.3 |
| TFT_eSPI | 2.5.43 |
| ArduinoJson | 7.4.3 |

El panel se configura vía `tft_setup.h` (define `USER_SETUP_LOADED` antes de
incluir `TFT_eSPI.h`), **sin tocar la librería instalada**. Así no se pisa la
configuración de otros proyectos.

---

## 2. Estructura de módulos

```
firmware/sensor_exterior/
├── sensor_exterior.ino      orquestador: setup(), loop(), estados, comandos
├── config.h                 pines y límites (lo único dependiente del hardware)
├── tft_setup.h              configuración de TFT_eSPI (pines del panel)
├── settings.h/.cpp          NVS: configuración editable + contadores
├── sensors.h/.cpp           SHT3X + TSL2561 (lectura, validación, autotest)
├── display_ui.h/.cpp        ST7789: lecturas, diagnóstico, portal
├── net_wifi.h/.cpp          conexión STA con backoff
├── button.h/.cpp            botón BOOT (gestos: corto / largo)
├── config_portal.h/.cpp     portal cautivo de configuración
├── uploader.h/.cpp          POST JSON a la API
├── diagnostics.h/.cpp       memoria, uptime, motivos de reset
└── watchdog.h/.cpp          Task WDT + supervisor esp_timer
```

### Responsabilidades

| Módulo | Qué hace |
|---|---|
| `settings` | NVS con dos namespaces (`cfg` config, `cnt` contadores). Config editable + contadores que sobreviven cortes de luz |
| `sensors` | I2C directo (sin librerías de terceros). SHT3X con CRC y validación; TSL2561 con sus **dos canales**, lux por tabla TAOS y anti-saturación automático |
| `display_ui` | 4 pantallas: splash, lecturas, diagnóstico, portal |
| `net_wifi` | STA con backoff progresivo; sobrevive a cortes donde la estación arranca antes que el router |
| `button` | Detecta pulsación corta / larga y emite un evento (el `.ino` decide la acción) |
| `config_portal` | Portal cautivo con DNS wildcard; formulario + `/status` con lecturas en vivo |
| `uploader` | POST JSON con timeouts amplios y TLS configurable (un intento; el reintento con backoff vive en el loop) |
| `diagnostics` | Uptime por `esp_timer` (sin desborde), heap, motivo de reset |
| `watchdog` | Doble capa: Task WDT (60 s) + supervisor `esp_timer` (600 s) |

---

## 3. Robustez (filosofía del diseño)

- **Watchdog doble:** Task WDT (núcleo del loop) + supervisor por `esp_timer`
  (core 0). Se dispara aunque el loop se trabe.
- **Cortes de luz ≠ cuelgues:** los contadores persistentes separan
  `power_on`/`brownout` (alimentación) de `crash_panic`/`wdt_reset` (firmware).
- **Reinicio controlado:** solo los fallos de **lectura** consecutivos (8)
  reinician el equipo. Un fallo de **envío** (API caída, sin WiFi) no reinicia:
  la lectura queda **pendiente en RAM** y se reintenta con backoff hasta
  entregarla (no se descarta por un fallo puntual). Ver
  [`CONECTIVIDAD.md`](CONECTIVIDAD.md).
- **Preparado para enlaces lentos (4G):** timeouts amplios (conexión 15 s, POST
  30 s), *modem sleep* desactivado y reconexión WiFi acotada que no congela el
  equipo. Ver [`CONECTIVIDAD.md`](CONECTIVIDAD.md).
- **Sin datos parciales:** si el SHT3X falla, no se envía payload.
- **Anti-desborde de `millis()`**: comparaciones con resta firmada (~49.7 días).
- **Config en caliente + NVS**: nada de reflashear para cambiar red, ID, API,
  frecuencia o calibración.

---

## 4. Compilar

```powershell
.\herramientas\compilar.ps1
```

O manualmente:

```powershell
$cli = "...\arduino-cli.exe"
& $cli compile --fqbn "esp32:esp32:esp32:PartitionScheme=min_spiffs" `
    --warnings all --build-path ".\build" ".\firmware\sensor_exterior"
```

### Uso verificado (equipo real)

| Métrica | Valor |
|---|---|
| Flash | 1.183.843 bytes (60 % de 1.966.080) |
| RAM | 49.496 bytes (15 % de 327.680) |
| Errores | 0 |
| Warnings del proyecto | 0 |

> Los warnings de `TFT_eSPI` (`TOUCH_CS pin not defined`, `missing initializer`)
> son internos de la librería e inevitables sin parchearla; no afectan.

---

## 5. Cargar en la placa

```powershell
.\herramientas\flashear.ps1 -Port COM20
```

El script **borra todo el flash** (`esptool erase-flash`) y luego carga
bootloader, particiones y app con `arduino-cli upload`. Borrar el flash limpia
firmwares previos (p. ej. un proyecto MicroPython antiguo).

Manualmente:

```powershell
& $esptool --port COM20 erase-flash
& $cli upload --fqbn "esp32:esp32:esp32:PartitionScheme=min_spiffs" `
    --port COM20 --build-path ".\build" ".\firmware\sensor_exterior"
```

---

## 6. Comandos por puerto serie (115200 baud)

| Tecla | Acción |
|---|---|
| `t` | autotest de sensores (escanea el bus I2C y lee todo) |
| `i` | informe de diagnóstico completo |
| `p` | abrir portal de configuración |
| `r` | reiniciar |
| `f` | restaurar valores de fábrica (borra config **y contadores**) |

## 7. Botón BOOT (GPIO0)

| Gesto | Acción |
|---|---|
| Pulsación corta | alterna pantalla de diagnóstico |
| Pulsación 3 s | abre el portal de configuración |

> GPIO0 es *strapping pin*: **no** se lee al arrancar. Se sondea en runtime. Si
> se presiona justo al energizar, el chip entra en modo descarga y no ejecuta
> el firmware. Para abrir el portal hay que presionarlo con la estación ya
> encendida.

---

## 8. Payload emitido

Ver [`API.md`](API.md). Resumen del sobre:

```json
{
  "device_id": "exterior_01",
  "api_key": "…",
  "sensor_readings": [{
    "ambient": { "temperature": 23.4, "humidity": 67.2 },
    "luminosity": 1240, "infrared": 48, "full_spectrum": 327,
    "light_sensor": { "saturated": false, "gain": 16, "integration": 1010, "scale": 1.0 },
    "timestamp": 172800, "uptime_s": 172800,
    "diagnostics": { "firmware": "1.0.0", "reset_reason": "POWERON", "…": "…" }
  }]
}
```
