# FITBA 2025 — Sensor Exterior

Estación agroclimática **exterior** basada en ESP32, pensada para medir el
ambiente por fuera de un invernadero y subir las lecturas al mismo
backend/API/dashboard que la **sonda de tres estratos** del proyecto
`FITBA_2025_UNAB / sensor_tres_niveles`.

Este repositorio contiene **todo lo necesario para replicar el equipo** y las
**especificaciones para los equipos de base de datos, API y frontend** que deban
extender el sistema para recibir y visualizar sus datos.

---

## ¿Qué mide?

| Medida | Sensor | Origen |
|---|---|---|
| Temperatura del aire exterior (°C) | SHT3X | registrada |
| Humedad relativa del aire exterior (% HR) | SHT3X | registrada |
| Luminosidad (lux) | TSL2561 | calculada (CH0/CH1 + tabla TAOS) |
| **Canal compuesto** (visible + IR) | TSL2561 | canal 0 crudo |
| **Canal infrarrojo** (IR) | TSL2561 | canal 1 crudo |

El sensor de luz se lee con **sus dos canales** además del lux calculado. Como la
estación está fuera del invernadero, la relación **IR / total** permite estimar la
**energía radiante recibida por las plantas** y distinguir luz solar directa de
luz difusa. Ver [`docs/SENSORES.md`](docs/SENSORES.md).

---

## ¿Cómo se acopla al proyecto `sensor_tres_niveles`?

| Dimensión | Acople |
|---|---|
| **Backend / API / dashboard** | Mismo endpoint `POST /api_recibir.php`, misma autenticación y misma base de datos multi-dispositivo. `device_id` propio (`exterior_01`). |
| **Arquitectura de firmware** | Mismos módulos y convenciones que `sonda_estratos_v3`: portal cautivo + NVS, watchdog doble, contadores que separan cortes de luz de cuelgues, diagnóstico completo. |
| **Contrato de datos** | Contrato v3, con un bloque `ambient` (temp/humedad) en lugar de los tres `estrato_*`. Ver [`docs/API.md`](docs/API.md). |

> La sonda de estratos mide el suelo/aire por niveles; esta estación aporta la
> serie **ambiental complementaria** (temperatura, humedad y luz exterior).

---

## Estructura del repositorio

```
FITBA_2025_Sensor_Exterior/
├── README.md
├── docs/
│   ├── REPLICACION.md        hardware, materiales, cableado y armado
│   ├── FIRMWARE.md           arquitectura, compilación y carga
│   ├── API.md                contrato del payload (para el equipo de API)
│   ├── BASE_DE_DATOS.md      esquema y extensión (para el equipo de BD)
│   ├── FRONTEND.md           requerimientos del dashboard (para frontend)
│   ├── SENSORES.md           sensores e interpretación energética de la luz
│   └── CONECTIVIDAD.md       subida de datos por 4G / enlaces lentos
├── ejemplos/
│   ├── payload_completo.json ejemplo del JSON que envía la estación
│   ├── payload_minimo.json   mínimo aceptable por la API
│   └── simulador_estacion.py simulador por HTTP para probar la API/BD
├── firmware/
│   └── sensor_exterior/      código fuente completo (Arduino C++ / ESP32)
└── herramientas/
    ├── instalar_toolchain.ps1  instala arduino-cli + core + librerías
    ├── compilar.ps1            compila el firmware
    └── flashear.ps1            borra el flash y carga el firmware
```

---

## Inicio rápido

### 1. Preparar el entorno (una vez)

```powershell
.\herramientas\instalar_toolchain.ps1
```

Instala `arduino-cli`, el core `esp32:esp32` (3.3.3) y las librerías
`TFT_eSPI` (2.5.43) y `ArduinoJson` (7.4.3).

### 2. Compilar

```powershell
.\herramientas\compilar.ps1
```

### 3. Cargar en la placa

```powershell
.\herramientas\flashear.ps1 -Port COM20
```

> El script **borra todo el flash** antes de cargar, para limpiar cualquier
> firmware previo (por ejemplo, un proyecto MicroPython antiguo).

### 4. Configurar (en campo)

1. La estación enciende y crea la red WiFi **`EXT-<device_id>`** (sin clave).
2. Conectar el celular y abrir `http://192.168.4.1/`.
3. Cargar red WiFi, `device_id`, URL de la API, API key, intervalo y calibración.
4. **Guardar y aplicar**. La estación se reinicia y comienza a subir datos.

> **Valores por defecto precargados** (editables en el portal): `device_id =
> exterior_01`, URL de la API `https://sensor.displaysur.online/api_recibir.php`,
> red WiFi `4G-UFI-854621` (pass `12345678`). Si no se cambian, la estación se
> conecta a esa red y apunta a ese endpoint con ese identificador, sin pasar por
> el portal.

Comandos por serie (115200 baud): `t` autotest · `i` diagnóstico · `p` portal ·
`r` reiniciar · `f` restaurar de fábrica.

---

## Documentación por rol

| Rol | Documento |
|---|---|
| Quiero **replicar el equipo** | [`docs/REPLICACION.md`](docs/REPLICACION.md) + [`docs/FIRMWARE.md`](docs/FIRMWARE.md) |
| Trabajo en la **base de datos** | [`docs/BASE_DE_DATOS.md`](docs/BASE_DE_DATOS.md) |
| Trabajo en la **API** | [`docs/API.md`](docs/API.md) |
| Trabajo en el **frontend / dashboard** | [`docs/FRONTEND.md`](docs/FRONTEND.md) |
| Quiero entender los **sensores y la energía** | [`docs/SENSORES.md`](docs/SENSORES.md) |
| La estación sube datos por **4G** / enlace lento | [`docs/CONECTIVIDAD.md`](docs/CONECTIVIDAD.md) |

---

## Proyecto relacionado

- `sensor_tres_niveles` / `sonda_estratos_v3` — sonda de tres estratos (mismo
  backend y dashboard). Ver repositorio `FITBA_2025_UNAB`.

---

## Licencia / Autoría

Proyecto académico **FITBA 2025 — UNAB**.
