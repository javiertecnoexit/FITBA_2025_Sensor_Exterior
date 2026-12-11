# Frontend — requerimientos del dashboard (estación exterior)

Documento para el **equipo de frontend**. Qué mostrar de la estación exterior y
cómo convivir con la sonda de tres estratos en el mismo dashboard. No requiere
leer el firmware.

> El dashboard es **multi-dispositivo**: debe manejar la sonda de estratos y la
> estación exterior a la vez. La forma de saber qué mostrar es
> `dispositivos.tipo` (`'estratos'` | `'exterior'`).

---

## 1. Pantallas sugeridas

| Pantalla | Contenido | Prioridad |
|---|---|---|
| **Resumen** | Todas las unidades (sonda + exterior), última lectura, alertas | Alta |
| **Detalle exterior** | Serie de temperatura y humedad ambiente | Alta |
| **Energía / luz** | Lux + ratio IR/total (energía recibida por las plantas) | **Alta** (valor del proyecto) |
| **Energía eléctrica** | Cortes de luz, cuelgues, salud | Media-alta |
| **Histórico** | Comparación entre períodos, exportación CSV | Media |
| **Administración** | Altas de equipos, ubicaciones, configuración | Media |

---

## 2. Resumen (multi-dispositivo)

Una tarjeta por unidad, diferenciando el tipo. Para la estación exterior:

- `device_id` y nombre/ubicación
- Última lectura: **temperatura y humedad ambiente** + hora
- Último **lux**
- Estado (ver §6), señal WiFi (`rssi`), versión de firmware
- Último corte de luz

```sql
SELECT d.device_id, d.tipo, d.nombre, d.ubicacion, d.ultima_lectura_utc,
       d.firmware_version,
       l.temp_ambiente, l.hum_ambiente, l.luminosity, l.rssi
FROM dispositivos d
LEFT JOIN lecturas l ON l.id = (
    SELECT l2.id FROM lecturas l2 WHERE l2.dispositivo_id = d.id
    ORDER BY l2.fecha_utc DESC LIMIT 1
)
WHERE d.activo = 1
ORDER BY d.tipo, d.nombre;
```

---

## 3. Detalle exterior — series temporales

### 3.1 Temperatura y humedad ambiente

Dos líneas (o dos paneles): `temp_ambiente` y `hum_ambiente`. Es la serie que
complementa a la sonda de estratos (ambiente exterior vs. interior por niveles).

### 3.2 Luz

Gráfico aparte, **escala propia**:

- Serie principal: `luminosity` (escala **logarítmica** recomendada; varía de 0
  a ~40 000 lux).
- **No** graficar `infrared` ni `full_spectrum` como "iluminación": son cuentas
  ADC crudas. Ver [`SENSORES.md`](SENSORES.md).

### Rangos de tiempo

Última hora · 24 h · 7 días · 30 días · rango personalizado. Para rangos amplios
usar `lecturas_agregadas` (ver [`BASE_DE_DATOS.md`](BASE_DE_DATOS.md)).

---

## 4. Energía recibida por las plantas (lo distintivo)

Aquí está el valor agronómico de esta estación. El TSL2561 entrega **dos
canales**: compuesto (`full_spectrum` = visible + IR) e infrarrojo (`infrared`).

### 4.1 Ratio IR / total

```
ratio_ir = infrared / full_spectrum
```

| `ratio_ir` | Interpretación |
|---|---|
| **Bajo** (≈ 0.1 – 0.25) | Luz **difusa** (cielo nublado, sombra) — menos energía radiante |
| **Alto** (≈ 0.3 – 0.5+) | Luz **solar directa** — mayor carga energética sobre el cultivo |

Gráfico recomendado: serie de `ratio_ir` con banda de referencia. Permite ver la
evolución de la calidad/energía de la luz a lo largo del día y la temporada.

### 4.2 Índice de energía (opcional)

Combinar lux y ratio para un indicador orientativo de carga radiante. **Documentar
cualquier fórmula propia**: los canales crudos permiten recalcular si cambia el
criterio. No inventar equivalencias físicas exactas sin calibrar.

### 4.3 Advertencias

- Verificar `luz_saturado`: si es `true`, el lux es poco confiable (mucha luz,
  el sensor llegó al tope). Marcar el punto como "rango excedido", no como error.
- Si `luminosity`, `infrared` y `full_spectrum` están **todos en 0**, es casi
  seguro fallo del sensor, no oscuridad.

---

## 5. Cortes de luz vs. cuelgues

Mismo panel que la sonda (reutilizable). Los contadores son **acumulativos y
persistentes**: para saber cuántos cortes hubo en un período, usar la tabla
`eventos_sistema` (que ya trae el delta calculado).

| Vista | Qué resuelve |
|---|---|
| Conteo por período | barras mensuales de cortes de luz |
| Línea de tiempo | cuándo ocurrió cada corte |
| Duración del corte | `fecha_utc` del evento `power_on` − última lectura anterior |
| Cortes vs. cuelgues | distingue problemas eléctricos de problemas del firmware |

> **Requisito del proyecto:** el equipo se alimenta de la red y se apaga con cada
> corte. Se quiere medir la frecuencia de cortes para decidir si merece acción
> (UPS, estabilizador, revisión). No es un defecto: es una métrica buscada.

---

## 6. Salud del dispositivo (compartido)

| Indicador | Fuente | Cuándo alertar |
|---|---|---|
| Silencio | `ultima_lectura_utc` | > 3× el intervalo sin datos |
| Señal WiFi | `rssi` | < −80 dBm sostenido |
| Memoria | `min_free_heap` | < 50 KB |
| Cuelgues | `crash_panic` + `wdt_reset` | cualquier incremento sostenido |
| Fallos de envío | `upload_fail` | ratio > 10 % |
| Fallos de lectura | `read_fail` | cualquier incremento sostenido |

### Estados de una unidad

| Estado | Criterio | Color |
|---|---|---|
| OK | última lectura < 3× intervalo | Verde |
| Demorada | entre 3× y 10× el intervalo | Ámbar |
| Sin conexión | > 10× el intervalo | Rojo |
| Luz saturada | `luz_saturado = true` | Ámbar (no es error) |

---

## 7. Manejo de tiempo (crítico)

> **La estación no tiene reloj.** `timestamp`/`uptime_s` son **segundos desde el
> arranque**, no una fecha. La fecha de cada punto es **`fecha_utc`**, la que
> asignó la API al recibir la lectura.

1. Ordenar y graficar **siempre** por `fecha_utc`, nunca por `timestamp`.
2. Almacenar en UTC, mostrar en zona local.
3. Ante un hueco, **no interpolar**: mostrarlo como hueco (puede ser un corte).
4. `uptime_s` se muestra como "tiempo desde el último arranque", no como fecha.

---

## 8. Exportación

- **CSV** por rango y equipo. Para el exterior:

```
device_id, fecha_utc, temp_ambiente, hum_ambiente, luminosity,
infrared, full_spectrum, luz_saturado, rssi
```

- **PNG/PDF** de gráficos para reportes.

---

## 9. Supuestos que el frontend NO debe hacer

| ❌ No asumir | ✅ En su lugar |
|---|---|
| Que `timestamp` es una fecha | Usar `fecha_utc` |
| Que todo dispositivo tiene estratos | Ver `dispositivos.tipo` |
| Que `infrared`/`full_spectrum` son lux | Son cuentas crudas (usar su ratio) |
| Que `luminosity` es siempre válido | Verificar `luz_saturado` |
| Que las lecturas llegan cada X exacto | El intervalo es configurable |
| Que los contadores empiezan en 0 | Pueden ser altos si el equipo ya corrió |
| Que faltan campos = error | El firmware agrega campos en versiones nuevas |
