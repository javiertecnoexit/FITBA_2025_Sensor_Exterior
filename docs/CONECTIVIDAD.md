# Conectividad en campo — enlace 4G

Documento sobre la subida de datos cuando la estación sale a Internet mediante un
**dispositivo 4G** (hotspot portátil), y cómo el firmware está preparado para que
el envío sea estable en ese escenario.

---

## 1. El problema

En campo la estación no tiene una red WiFi local rápida: la salida a Internet es
un **dispositivo 4G**. Eso implica:

| Característica del 4G | Efecto en la subida |
|---|---|
| Latencia alta y variable (decenas–cientos de ms) | DNS + TCP + **handshake TLS** tardan varios segundos |
| Enlace intermitente (cobertura, tráfico, reconexiones) | Cortes y timeouts esporádicos |
| Ancho de banda bajo / saturado | Pérdida de paquetes, respuestas lentas |

El payload es pequeño (~600 bytes), así que **el problema no es el ancho de banda,
sino la latencia, el establecimiento de conexión y las caídas intermitentes.**

---

## 2. Qué hace el firmware ahora

### 2.1 Timeouts amplios (Nivel 1)

En `config.h`:

```cpp
#define API_CONNECT_TIMEOUT_MS 15000   // DNS + TCP + inicio de TLS
#define API_TIMEOUT_MS         30000   // timeout total de cada POST
#define WIFI_CONNECT_QUICK_MS    8000  // intento de reconexión acotado
```

Antes eran 5 s de conexión / 10 s de POST, insuficientes: el intento caducaba
antes de completar el TLS. Ahora hay margen de sobra.

### 2.2 Modem sleep desactivado (Nivel 1)

```cpp
WiFi.setSleep(false);
```

El *modem sleep* del ESP32 aumenta la latencia y los paquetes perdidos en el
enlace local hacia el hotspot. Al desactivarlo, el tramo WiFi local responde
mejor (el equipo está alimentado por red, así que el ahorro no aporta nada).

### 2.3 Reintento persistente con backoff (Nivel 2) — la mejora clave

Antes, si un envío fallaba, **la lectura se descartaba** y no se reintentaba
hasta el siguiente ciclo de lectura (10 min). En un enlace intermitente eso
significaba perder datos constantemente.

Ahora:

- La lectura no entregada queda **pendiente en RAM**.
- Se reintenta **en paralelo al ciclo de lectura**, sin esperar al siguiente ciclo.
- **Backoff exponencial** con tope y aleatoriedad: 15 s → 30 s → 60 s → … → 5 min
  (±20 %). Empieza agresivo y se espacia para no martillear un enlace caído.
- En cuanto el servidor acepta (`200`), se entrega y se limpia el pendiente.

> **Comportamiento:** si llega una lectura nueva mientras hay una pendiente, la
> nueva reemplaza a la anterior. Se entrega **la más reciente** en cuanto el
> enlace lo permite (no hay búfer de varias lecturas: es una decisión de diseño).

### 2.4 Reconexión WiFi acotada

`connectQuick()` intenta reconectar al hotspot **una sola vez y con timeout corto
(8 s)**, sin las esperas largas. Así, si el hotspot está caído, el equipo **no se
congela varios minutos**; simplemente reintenta más tarde según el backoff del
envío.

**También en el arranque** se usa esta conexión rápida y acotada (8 s). Si el
WiFi por defecto no está disponible al encender, la estación **empieza a medir
enseguida**, responde al botón y al puerto serie, y reintenta el WiFi en segundo
plano. Antes podía bloquear hasta ~2,5 min en el arranque.

---

## 3. Qué NO cambia para el backend

El payload sigue siendo el mismo: `{ device_id, api_key, sensor_readings:[...] }`
con un elemento. **Cero cambios en la API ni en la base de datos.** Lo único que
puede variar es **cuándo** llega una lectura (puede llegar más tarde, al
recuperarse el enlace). La API ya lo tolera porque:

- La fecha la pone el servidor al recibirla.
- La **idempotencia** evita duplicados si la respuesta se perdió.

---

## 4. Cómo verificarlo en campo

Monitor serie a **115200 baud**. Mensajes que indican el estado del envío:

```
[ENVIO] Enviando lectura pendiente...
[ENVIO] Lectura entregada.                  ← OK (hubo 200)

[ENVIO] Fallo (Timeout). Se reintenta con backoff.
[ENVIO] Proximo reintento en 30 s.          ← reintento programado

[ENVIO] Sin WiFi: no se puede enviar. Se reintenta luego.
```

Comandos útiles:

| Tecla | Qué muestra |
|---|---|
| `i` | diagnóstico: `Envios OK/fallo`, `WiFi ... RSSI`, `Uptime` |
| `t` | autotest de sensores |

---

## 5. Consejos de instalación para 4G

- **Antena y ubicación del hotspot 4G:** señal estable y buena cobertura (RSSI
  alto) reducen reintentos y consumo.
- **Evitar que el hotspot entre en ahorro/apagado automático**; si el dispositivo
  4G se duerme, añade una latencia extra en cada subida.
- **Alimentación estable** del hotspot: un corte del 4G equivale a perder el
  enlace, y el firmware reintentará hasta 5 min de tope.
- **Intervalo de envío:** con enlace lento conviene un intervalo no demasiado
  corto (p. ej. 5–10 min) para no saturar el 4G ni gastar datos.

---

## 6. Mejoras futuras posibles (no implementadas)

| Idea | Beneficio | Requisito |
|---|---|---|
| **Búfer de varias lecturas** en NVS y envío en lote (varias en `sensor_readings`) | No perder N lecturas durante cortes largos; una sola petición lleva varias | Confirmar que la API itera el array |
| **Cachear la IP resuelta** del endpoint | Evita una consulta DNS por envío en 4G | Manejo de SNI/Host en HTTPS |
| **Keep-alive / reutilizar conexión TLS** | Ahorra el handshake en reintentos seguidos | Soporte del servidor PHP |

Se dejaron fuera por simplicidad; el contrato de la API ya contempla el búfer de
varias lecturas si se decide implementarlo.
