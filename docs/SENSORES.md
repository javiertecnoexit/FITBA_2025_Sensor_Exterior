# Sensores e interpretación energética de la luz

Detalle de los sensores de la estación exterior y, sobre todo, cómo interpretar
el sensor de dos canales para estimar la **energía recibida por las plantas**.

---

## 1. Sensores

| Sensor | Interfaz | Dir. | Mide |
|---|---|---|---|
| **SHT3X** | I2C (SDA 21 / SCL 22) | `0x44` | Temperatura (°C) y humedad relativa (% HR) del aire exterior |
| **TSL2561** | I2C (mismo bus) | `0x39` | Luminosidad y sus dos canales espectrales |

Ambos en el **mismo bus I2C** a 100 kHz. Comunicación directa por registro (sin
librerías de terceros), con CRC en el SHT3X y reintentos.

---

## 2. SHT3X — temperatura y humedad

- Single-shot, repeatability alta, con **CRC-8** por palabra (polinomio 0x31).
- Validación de rango: temperatura −40…125 °C, humedad 0…100 %.
- **Si falla, no se envía payload** (sin datos parciales de temp/humedad).

---

## 3. TSL2561 — el sensor de dos canales

El TSL2561 tiene **dos fotodiodos**:

| Canal | Registro | Contenido |
|---|---|---|
| **CH0** (`full_spectrum`) | `0x0C` | Visible + infrarrojo (compuesto / *broadband*) |
| **CH1** (`infrared`) | `0x0E` | Solo infrarrojo |

### 3.1 Luminosidad (lux)

Se calcula con la **fórmula oficial TAOS/AMS** (coeficientes B/M y umbrales de
ratio), no una aproximación lineal. Usa ambos canales y el tiempo de integración
y ganancia reales. Ajustable con un factor de calibración (`scale`).

### 3.2 Los canales crudos

Además del lux, la estación **reporta CH0 e IR crudos**. Esto es deliberado: los
canales permiten recalcular lux con otra fórmula, detectar degradación/suciedad
del sensor y, sobre todo, **analizar la energía de la luz** (ver §4).

> ⚠️ **`infrared` y `full_spectrum` NO son lux.** Son cuentas ADC sin calibrar
> (0–65535). No graficarlas como iluminación ni mezclarlas con `luminosity`.

### 3.3 Anti-saturación

Con sol intenso los canales pueden llegar al tope (65535). El firmware **baja
automáticamente** el tiempo de integración y/o la ganancia y reintenta, para no
producir lecturas inútiles. Si aun así satura, marca
`light_sensor.saturated = true` ⇒ el lux es poco confiable (pero el equipo está
bien; **no es un error**).

| Metadato | Valores | Significado |
|---|---|---|
| `gain` | 1 / 16 | Ganancia usada realmente |
| `integration` | 137 / 1010 / 4020 | Integración en décimas de ms (13,7 / 101 / 402 ms) |
| `scale` | 0,01…1000 | Factor de corrección sobre lux (1,0 = sin corrección) |
| `saturated` | bool | Algún canal al tope |

---

## 4. Interpretación energética (por qué dos canales)

La estación está **fuera del invernadero**, donde la luz define la energía que
reciben las plantas. El lux mide **iluminación percibida**, pero la **energía
radiante** depende del contenido espectral. La relación entre los dos canales
entrega esa información:

```
ratio_ir = infrared / full_spectrum      (CH1 / CH0)
```

| `ratio_ir` | Condición | Energía sobre el cultivo |
|---|---|---|
| **Bajo** (≈ 0.10 – 0.25) | Luz **difusa** (nublado, sombra, cielo cubierto) | Menor carga radiante |
| **Alto** (≈ 0.30 – 0.50+) | Luz **solar directa** | Mayor carga radiante / calor |

### Usos agronómicos

- **Carga térmica/radiante:** un `ratio_ir` alto y sostenido con lux altos indica
  estrés por radiación directa; útil para decidir sombreo o riego.
- **Calidad de la luz:** distinguir horas de sol directo de luz difusa a lo largo
  del día y la temporada.
- **Complemento de la sonda de estratos:** el exterior da la radiación de entrada;
  la sonda de estratos muestra cómo se traduce en el gradiente interior.

### Recomendaciones de visualización

- Graficar `luminosity` (log) y `ratio_ir` (0–1) en paneles separados.
- Marcar los puntos con `saturated = true` como "rango excedido".
- Si los tres valores de luz están en 0 ⇒ probable fallo del sensor, no oscuridad.

> **Nota:** el `ratio_ir` es un **indicador cualitativo**, no una medida física
> calibrada de W/m². Para equivalencias energéticas exactas haría falta
> calibración contra un radiómetro de referencia. Los canales crudos permiten
> hacerlo más adelante sin cambiar el firmware.
