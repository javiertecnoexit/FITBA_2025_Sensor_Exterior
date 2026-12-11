# Base de datos — extensión para la estación exterior

Documento para el **equipo de base de datos**. Explica cómo recibir y almacenar
las lecturas de la estación exterior **reutilizando el esquema multi-dispositivo**
del sistema `sensor_tres_niveles`, sin crear tablas por equipo.

> **Principios (los mismos del sistema base)**
>
> 1. **El tiempo lo pone el servidor.** Nunca el dispositivo.
> 2. **Multi-dispositivo.** Nada de tablas por equipo. La estación exterior es un
>    `device_id` más en `dispositivos`.
> 3. **El registro crudo se conserva** (`payload_json`), las agregaciones van aparte.
> 4. **Los contadores son acumulativos.** Se guardan tal cual y se derivan deltas.

---

## 1. La estación exterior es un TIPO de dispositivo

El sistema ya soporta la sonda de tres estratos (`estratos_*`). La estación
exterior (`exterior_*`) reporta **ambiente** en lugar de estratos. La forma más
simple y compatible de soportarla es:

1. Marcar el **tipo** de dispositivo en `dispositivos`.
2. Agregar columnas **anulables** para el ambiente en `lecturas` (y agregados).
3. Reutilizar tal cual las columnas de **luz**, **diagnóstico**, **contadores**,
   `payload_json` y la tabla `eventos_sistema`, que son idénticas.

> Las columnas de estrato (`temp_alto/medio/bajo`) quedan `NULL` para el
> exterior; las de ambiente (`temp_ambiente/hum_ambiente`) quedan `NULL` para la
> sonda. Cada equipo llena solo lo suyo. Es simple, consultable y no rompe lo
> existente.

---

## 2. Cambios en `dispositivos`

Agregar el tipo de equipo (para que el frontend sepa qué mostrar):

```sql
ALTER TABLE dispositivos
    ADD COLUMN tipo ENUM('estratos','exterior') NOT NULL DEFAULT 'estratos'
        AFTER device_id;
```

Dar de alta la estación:

```sql
INSERT INTO dispositivos (device_id, tipo, nombre, ubicacion, api_key_hash, firmware_version)
VALUES ('exterior_01', 'exterior', 'Estacion exterior', 'Exterior invernadero 1',
        '<hash_de_la_api_key>', '1.0.0');
```

> `api_key_hash`: guardar el hash (bcrypt/argon2 o SHA-256 con sal), nunca la
> clave en claro. La clave viaja en cada payload y se compara contra el hash.

---

## 3. Cambios en `lecturas`

Agregar las dos columnas de ambiente (anulables):

```sql
ALTER TABLE lecturas
    ADD COLUMN temp_ambiente DECIMAL(5,2) NULL
        AFTER hum_bajo,
    ADD COLUMN hum_ambiente  DECIMAL(5,2) NULL
        AFTER temp_ambiente;
```

El resto de la tabla (luz, diagnóstico, contadores, `payload_json`) **no cambia**:

```sql
-- Referencia: columnas que ya existen y la estación exterior reutiliza
--   luminosity, infrared, full_spectrum, luz_saturado, luz_ganancia,
--   luz_integracion_dms, luz_escala,
--   firmware_version, reset_reason, free_heap, min_free_heap, rssi,
--   cnt_power_on, cnt_brownout, cnt_crash_panic, cnt_wdt_reset, cnt_sw_reset,
--   cnt_upload_ok, cnt_upload_fail, cnt_read_ok, cnt_read_fail,
--   uptime_s, boot_count, payload_json
```

> `SMALLINT UNSIGNED` para `infrared`/`full_spectrum` cubre exactamente 0–65535,
> el rango del ADC del TSL2561. `DECIMAL(5,2)` cubre de sobra −40…125 °C.

---

## 4. `eventos_sistema` y `lecturas_agregadas` (sin cambios de estructura)

- **`eventos_sistema`** se puebla igual: al recibir una lectura, comparar los
  contadores con la lectura anterior del mismo `device_id` e insertar el delta
  (`power_on`, `brownout`, `crash`, `watchdog`, `sw_reset`). Sirve para medir
  **cortes de luz vs. cuelgues**.

- **`lecturas_agregadas`**: agregar `temp_ambiente_avg/min/max` y
  `hum_ambiente_avg/min/max` si se quiere agregar el exterior:

```sql
ALTER TABLE lecturas_agregadas
    ADD COLUMN temp_ambiente_avg DECIMAL(5,2) NULL,
    ADD COLUMN temp_ambiente_min DECIMAL(5,2) NULL,
    ADD COLUMN temp_ambiente_max DECIMAL(5,2) NULL,
    ADD COLUMN hum_ambiente_avg  DECIMAL(5,2) NULL,
    ADD COLUMN hum_ambiente_min  DECIMAL(5,2) NULL,
    ADD COLUMN hum_ambiente_max  DECIMAL(5,2) NULL;
```

---

## 5. Consultas típicas para la estación exterior

### Última lectura

```sql
SELECT d.device_id, l.temp_ambiente, l.hum_ambiente,
       l.luminosity, l.infrared, l.full_spectrum, l.fecha_utc
FROM dispositivos d
JOIN lecturas l ON l.id = (
    SELECT l2.id FROM lecturas l2
    WHERE l2.dispositivo_id = d.id
    ORDER BY l2.fecha_utc DESC LIMIT 1
)
WHERE d.tipo = 'exterior' AND d.activo = 1;
```

### Serie para graficar (últimas 24 h)

```sql
SELECT fecha_utc, temp_ambiente, hum_ambiente, luminosity, infrared, full_spectrum
FROM lecturas
WHERE dispositivo_id = ? AND fecha_utc >= UTC_TIMESTAMP() - INTERVAL 24 HOUR
ORDER BY fecha_utc;
```

### Ratio de energía lumínica (IR / total)

```sql
SELECT fecha_utc,
       luminosity,
       infrared, full_spectrum,
       ROUND(infrared / NULLIF(full_spectrum,0), 3) AS ratio_ir
FROM lecturas
WHERE dispositivo_id = ? AND fecha_utc >= ? AND fecha_utc <= ?
ORDER BY fecha_utc;
```

> `ratio_ir` bajo ⇒ luz difusa; alto ⇒ luz solar directa. Es la base de la
> estimación energética (ver [`SENSORES.md`](SENSORES.md)).

### Cortes de luz por mes (compartido con la sonda)

```sql
SELECT DATE_FORMAT(fecha_utc, '%Y-%m') AS mes, SUM(cantidad) AS cortes
FROM eventos_sistema
WHERE dispositivo_id = ? AND tipo = 'power_on'
GROUP BY mes ORDER BY mes DESC;
```

---

## 6. Volumen y retención

Igual que la sonda: a 10 min, ~144 registros/día y ~52 600/año por equipo. Con
varios equipos, considerar particionar `lecturas` por mes y retener el crudo
12 meses (más allá, basta la agregación diaria). `payload_json` puede retenerse
solo 30 días si pesa.

---

## 7. Reglas que la API debe garantizar al insertar

1. **Asignar `fecha_utc` en el servidor** (NTP). Nunca confiar en `timestamp`.
2. **Resolver `device_id` → `dispositivo_id`**; `404` si no existe (o alta automática).
3. **Actualizar** `ultimo_contacto_utc` y `ultima_lectura_utc` en cada recepción.
4. **Actualizar `firmware_version`** desde `diagnostics.firmware`.
5. **Calcular deltas** de contadores y poblar `eventos_sistema`.
6. **Tolerancia a campos desconocidos**: ignorarlos sin fallar.
7. **Validar rangos**; fuera de rango físico ⇒ guardar `NULL` y loguear, sin
   rechazar el payload entero.
8. **Respetar el tipo**: si `dispositivos.tipo = 'exterior'`, leer `ambient`;
   si es `estratos`, leer `estrato_*`. No mezclar.
