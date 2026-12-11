# Réplica del hardware

Guía para construir una unidad idéntica a la estación exterior validada en
campo. Todos los pines están verificados en el equipo real.

---

## 1. Materiales (BOM)

| # | Componente | Detalle | Cantidad |
|---|---|---|---|
| 1 | **ESP32 DevKit** | ESP32-D0WD (dual core, WiFi). Cualquier DevKit con los GPIO citados sirve | 1 |
| 2 | **SHT3X** | Sensor de temperatura + humedad (I2C). Breakout o chip. Dir. `0x44` | 1 |
| 3 | **TSL2561** | Sensor de luminosidad de dos canales (I2C). Dir. `0x39` | 1 |
| 4 | **Pantalla ST7789** | 240×240 SPI, **sin pin CS** (va atado a GND internamente) | 1 |
| 5 | Cableado | Dupont hembra-hembra o PCB. Cables I2C cortos | — |
| 6 | Alimentación | 5 V estables (USB o fuente). La estación se apaga con cada corte | 1 |
| 7 | Estanqueidad | Gabinete IP65 o superior (está a la intemperie) + proteger el sensor de luz de la lluvia directa | 1 |

> **Importante sobre la pantalla:** el panel usado **no tiene pin CS** (va atado a
> GND internamente → siempre seleccionado, write-only). Si tu módulo sí trae CS,
> ver la nota en [`../firmware/sensor_exterior/config.h`](../firmware/sensor_exterior/config.h).

---

## 2. Cableado (verificado en el equipo real)

### Bus I2C #0 — SHT3X + TSL2561 (compartido)

| Señal | GPIO | Destino |
|---|---|---|
| SDA | **21** | SHT3X (SDA) + TSL2561 (SDA) |
| SCL | **22** | SHT3X (SCL) + TSL2561 (SCL) |
| SHT3X | — | dirección **0x44** |
| TSL2561 | — | dirección **0x39** (pin ADD flotante) |

Ambos sensores cuelgan del **mismo bus**. Frecuencia 100 kHz (cables largos ⇒
estable). Añadir pull-ups de 4.7 kΩ a 3.3 V si el breakout no los trae.

### Pantalla ST7789 240×240 (SPI)

| Señal | GPIO | Nota |
|---|---|---|
| SCLK | **18** | reloj SPI |
| MOSI | **23** | datos (write-only, no se usa MISO) |
| DC | **2** | data/command |
| RST | **4** | reset |
| BL | **32** | backlight (HIGH = encendido) |
| CS | *(no cableado)* | el panel no lo usa; se reserva GPIO 26 solo para la librería |

> Los pines de la pantalla son **propios de esta estación** y **no** coinciden con
> los de la sonda de tres estratos (ella usa CS 5 / DC 16 / RST 17 / BL 13).

### Botón de configuración

| Señal | GPIO | Nota |
|---|---|---|
| BOOT | **0** | pulsación larga 3 s abre el portal. Es *strapping pin*: no presionar al energizar |

---

## 3. Esquema de conexiones (resumen)

```
                 ┌─────────────────────┐
                 │      ESP32          │
                 │                     │
   SDA ──────────┤ GPIO21              │
   SCL ──────────┤ GPIO22              │
                 │                     │
   SCLK ─────────┤ GPIO18              │
   MOSI ─────────┤ GPIO23              │
   DC   ─────────┤ GPIO2               │
   RST  ─────────┤ GPIO4               │
   BL   ─────────┤ GPIO32              │
                 │                     │
   BTN ──────────┤ GPIO0 (BOOT)        │
                 └─────────────────────┘
        │              │              │
      SHT3X         TSL2561        ST7789
     (0x44)        (0x39)        240x240
```

---

## 4. Armado y verificación

1. Cablear según la tabla. Verificar 3.3 V y GND de cada sensor.
2. Cargar el firmware (ver [`FIRMWARE.md`](FIRMWARE.md)).
3. Abrir monitor serie a **115200 baud** y verificar el arranque:
   - `SHT3X @0x44 OK` y `TSL2561 ID: 0x50 ... OK`
   - Si un sensor no responde: revisar dirección I2C y pull-ups.
4. Comando `t` (autotest): escanea el bus I2C y lee todo, mostrando
   temperatura, humedad, lux y **los dos canales** de luz.
5. Comando `i` (diagnóstico): confirma contadores, heap y estado.
6. Pantalla: debe mostrar splash, luego ambiente + luz.

---

## 5. Instalación en campo

- Orientar el **sensor de luz** hacia arriba, sin sombra del gabinete, para medir
  la radiación que reciben las plantas. Protegerlo de la lluvia directa (domo
  transparente difuso).
- El **SHT3X** debe quedar ventilado pero protegido del sol directo y la lluvia.
- Estanquear el gabinete; dejar un drenaje por si entra condensación.
- Alimentación estable. Recuerde: cada corte de luz reinicia el equipo y suma un
  corte en los contadores (esa es una métrica buscada, no un defecto).

---

## 6. Configuración inicial

Al encender sin configurar, la estación abre el portal:

- Red WiFi **`EXT-<device_id>`** (sin clave) → `http://192.168.4.1/`
- Cargar: red WiFi, `device_id`, URL de la API, API key, intervalo y calibración
  del sensor de luz.
- **Guardar y aplicar** → se reinicia y comienza a medir y subir datos.

Ver [`FIRMWARE.md`](FIRMWARE.md) y [`API.md`](API.md).
