# Contrato de la API — Estación exterior

Documento normativo para el **equipo de API**. Define exactamente qué envía la
estación exterior, qué debe responder el servidor y qué debe garantizar la base
de datos.

> **Versión del contrato:** `1.0`
> **Firmware asociado:** `sensor_exterior` v1.0.0
> **Hereda el contrato v3** de `sonda_estratos_v3`, con la diferencia del bloque
> `ambient`. Comparte endpoint, autenticación y semántica.

---

## 1. Endpoint y autenticación

Idénticos a la sonda de tres estratos:

```
POST https://<host>/api_recibir.php
Content-Type: application/json
```

Autenticación **en el cuerpo** del JSON (`"api_key": "…"`). La API debe validar
la clave antes de procesar y responder `401` si es incorrecta. Mismo endpoint y
mismo registro de dispositivo que la sonda: ambos conviven en el backend
multi-dispositivo, diferenciados por `device_id`.

---

## 2. Cuerpo de la petición

```json
{
  "device_id": "exterior_01",
  "api_key": "…",

  "sensor_readings": [
    {
      "ambient": {
        "temperature": 23.4,
        "humidity": 67.2
      },

      "luminosity": 1240,
      "infrared": 48,
      "full_spectrum": 327,

      "light_sensor": {
        "saturated":   false,
        "gain":        16,
        "integration": 1010,
        "scale":       1.0
      },

      "timestamp": 172800,
      "uptime_s":  172800,

      "diagnostics": {
        "firmware":      "1.0.0",
        "reset_reason":  "POWERON",
        "boot_count":    42,
        "power_on":      12,
        "brownout":       1,
        "crash_panic":    0,
        "wdt_reset":      1,
        "sw_reset":       3,
        "upload_ok":     40,
        "upload_fail":    2,
        "read_ok":       42,
        "read_fail":      0,
        "free_heap":  187232,
        "min_free_heap": 171000,
        "rssi":         -61
      }
    }
  ]
}
```

### Por qué `sensor_readings` es un array

Compatibilidad con el formato que la API ya recibe. En la práctica **la estación
envía exactamente un elemento**. La API puede recorrerlo como array (correcto) o
tomar el primer elemento (aceptable).

---

## 3. Diferencia respecto de la sonda de tres estratos

| Sonda (`estratos_01`) | Exterior (`exterior_01`) |
|---|---|
| `estrato_alto`, `estrato_medio`, `estrato_bajo` | `ambient` |
| `luminosity`, `infrared`, `full_spectrum`, `light_sensor` | igual |
| `timestamp`, `uptime_s`, `diagnostics` | igual |

El bloque `ambient` tiene **la misma forma** `{ temperature, humidity }` que cada
bloque de estrato, para mantener consistencia de tipos. La estación exterior
**no mide estratos**: mide ambiente exterior.

> **Regla multi-dispositivo:** la API no debe asumir la misma forma de lectura
> para todos los dispositivos. Cada tipo de equipo reporta sus medidas. Aplicar
> la tolerancia del contrato (ignorar campos desconocidos).

---

## 4. Diccionario de campos (lo propio del exterior)

### `ambient` — ambiente exterior

| Campo | Tipo | Unidad | Rango válido | Descripción |
|---|---|---|---|---|
| `temperature` | number (1 decimal) | **°C** | −40,0 … 125,0 | Temperatura del aire exterior (SHT3X) |
| `humidity` | number (1 decimal) | **% HR** | 0,0 … 100,0 | Humedad relativa del aire exterior (SHT3X) |

> Si el SHT3X falla, **no se envía payload** (sin datos parciales). Un hueco en
> la serie = lectura inválida.

### Luz (idéntico a la sonda)

| Campo | Tipo | Unidad | Rango | Descripción |
|---|---|---|---|---|
| `luminosity` | integer | **lux** | 0 … ~40000 | Luminosidad calculada (tabla TAOS/AMS) |
| `infrared` | integer | cuenta cruda | 0 … 65535 | Canal 1 del TSL2561 (IR) |
| `full_spectrum` | integer | cuenta cruda | 0 … 65535 | Canal 0 del TSL2561 (visible + IR) |

> ⚠️ **`infrared` y `full_spectrum` NO son lux.** Son cuentas ADC sin calibrar.
> No graficarlas como iluminación. Su **relación** (`infrared / full_spectrum`)
> es un indicador de calidad/energía de la luz (ver [`SENSORES.md`](SENSORES.md)).

### `light_sensor` — metadatos (idéntico a la sonda)

| Campo | Tipo | Valores | Descripción |
|---|---|---|---|
| `saturated` | boolean | `true`/`false` | `true` si algún canal llegó a 65535 → lux poco confiable |
| `gain` | integer | `1` o `16` | Ganancia usada realmente |
| `integration` | integer | `137`, `1010`, `4020` | Integración en **décimas de ms** (137 = 13,7 ms) |
| `scale` | number (3 dec.) | 0,01 … 1000 | Factor de calibración sobre lux (1,0 = sin corrección) |

### Tiempo (idéntico a la sonda — punto crítico)

| Campo | Tipo | Descripción |
|---|---|---|
| `timestamp` | integer | **Segundos desde el arranque. NO es un epoch.** |
| `uptime_s` | integer | Igual que `timestamp` (redundante a propósito). |

> ## ⚠️ Punto crítico del contrato
>
> **La estación NO tiene reloj (RTC).** No puede saber la fecha ni la hora. El
> valor que manda son segundos de uptime, que **se reinicia a 0 en cada arranque**.
>
> **La fecha y hora de la lectura las asigna la API**, con el reloj del servidor
> (NTP), al recibir la petición. Es la única fuente de tiempo válida.
> **Nunca** usar `timestamp` para ordenar por fecha. `timestamp`/`uptime_s` +
> `boot_count` permiten detectar reinicios y deduplicar.

### `diagnostics` (idéntico a la sonda)

Contadores **acumulativos que persisten en flash** (sobreviven cortes de luz).
Permiten separar **cortes eléctricos** (`power_on`, `brownout`) de **cuelgues**
(`crash_panic`, `wdt_reset`). Semántica completa en el `API.md` de la sonda.
La API debe calcular deltas entre lecturas para poblar eventos.

---

## 5. Respuesta del servidor y reintentos

- Solo **`200`** = éxito. Cualquier otro código, timeout o error de red = fallo.
- **Timeouts amplios** (aptos para enlaces lentos como 4G): conexión **15 s**,
  POST **30 s**.
- **Reintento persistente:** si un envío falla, el firmware **conserva la lectura
  como pendiente** y la reintenta con **backoff exponencial** (15 s → 30 s → 60 s
  → … → **5 min** de tope, con ±20 % de aleatoriedad) **hasta que el servidor
  acepte**. El dato **no se descarta** por un fallo puntual de red.
- **Sin cola de varias lecturas:** si llega una lectura nueva mientras hay una
  pendiente, la nueva reemplaza a la anterior (se entrega la más reciente). El
  array `sensor_readings` lleva normalmente **un** elemento.
- **Idempotencia:** un mismo registro puede llegar más de una vez (p. ej. si el
  servidor aceptó pero la respuesta se perdió). La API debe tolerarlo. Estrategia
  recomendada sin tocar firmware: **deduplicación tolerante** por
  `(device_id, timestamp/uptime_s, boot_count)`.

---

## 6. Códigos sugeridos

| Código | Cuándo |
|---|---|
| `200` | Registro aceptado |
| `400` | JSON malformado u obligatorios ausentes |
| `401` | `api_key` incorrecta |
| `404` | `device_id` desconocido |
| `413` | Payload demasiado grande |
| `429` | Demasiadas peticiones |
| `500` | Error interno |

---

## 7. Casos borde

| Situación | Qué llega | Qué hacer |
|---|---|---|
| Sensor de luz saturado | `light_sensor.saturated = true` | Marcar el punto como "rango excedido", no como lectura válida |
| Sensor de luz falló | `luminosity: 0`, `infrared: 0`, `full_spectrum: 0` | Los tres en cero a la vez es casi seguro fallo, no oscuridad |
| **Fallo del SHT3X** | **No llega payload** | Hueco en la serie = lectura inválida |
| Sin WiFi | No llega nada | El hueco se ve por ausencia; `upload_fail` sigue contando |
| Payload con campos desconocidos | — | **Ignorarlos sin fallar.** El firmware agrega campos en versiones nuevas |

---

## 8. Mapeo payload → columnas de BD

Para el equipo de API, correspondencia con el esquema propuesto en
[`BASE_DE_DATOS.md`](BASE_DE_DATOS.md):

| Campo del payload | Columna `lecturas` |
|---|---|
| `ambient.temperature` | `temp_ambiente` |
| `ambient.humidity` | `hum_ambiente` |
| `luminosity` | `luminosity` |
| `infrared` | `infrared` |
| `full_spectrum` | `full_spectrum` |
| `light_sensor.saturated` | `luz_saturado` |
| `light_sensor.gain` | `luz_ganancia` |
| `light_sensor.integration` | `luz_integracion_dms` |
| `light_sensor.scale` | `luz_escala` |
| `timestamp` / `uptime_s` | `uptime_s` |
| `diagnostics.*` | columnas `cnt_*` + `firmware_version`, `reset_reason`, `free_heap`, `min_free_heap`, `rssi` |
| *(todo)* | `payload_json` (copia cruda) |

---

## 9. Ejemplo mínimo aceptable

```json
{
  "device_id": "exterior_01",
  "api_key": "…",
  "sensor_readings": [
    {
      "ambient": { "temperature": 23.4, "humidity": 67.2 },
      "luminosity": 1240,
      "timestamp": 172800
    }
  ]
}
```
