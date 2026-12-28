#pragma once

// ============================================================
//  CONFIG.H — Constantes de compilación (pines y límites)
//  ESTACIÓN EXTERIOR — firmware "sensor_exterior"
//
//  Acá solo se definen cosas que dependen del HARDWARE.
//  Todo lo demás (WiFi, API, intervalos, calibración) se
//  configura en caliente desde el portal cautivo y se guarda
//  en NVS. Ver settings.h
//
//  IMPORTANTE — Hardware conservado del proyecto anterior:
//    · ESP32 DevKit
//    · I2C (SDA 21 / SCL 22): SHT3X @0x44 + TSL2561 @0x39
//    · Pantalla ST7789 240x240: SCLK 18 / MOSI 23 / DC 2 /
//      RST 4 / BL 32
//  Estos pines NO son los de la sonda de tres estratos; no
//  copiar su config.h. Ver tft_setup.h para el panel.
// ============================================================


// ------------------------------------------------------------
//  Identidad del firmware
// ------------------------------------------------------------
#define FW_NAME        "sensor_exterior"
#define FW_VERSION     "1.0.0"


// ------------------------------------------------------------
//  Bus I2C #0 — SHT3X (temp/humedad) + TSL2561 (luz)
//  Ambos comparten el mismo bus en esta estación.
// ------------------------------------------------------------
#define I2C0_SDA         21
#define I2C0_SCL         22
#define I2C0_FREQ_HZ     100000  // 100 kHz: cables largos => estable

#define ADDR_SHT3X       0x44    // SHT3X temp/humedad
#define ADDR_TSL2561     0x39    // TSL2561 luz (ADD flotante)


// ------------------------------------------------------------
//  Bus SPI — Pantalla ST7789 240x240
//  (deben coincidir con tft_setup.h de TFT_eSPI)
//
//  OJO sobre TFT_CS: este panel NO tiene pin CS (va atado a GND
//  internamente => siempre seleccionado / write-only). Pero
//  TFT_eSPI exige un número de pin para TFT_CS, así que se
//  reserva un GPIO libre que NO está cableado a la pantalla.
//  TFT_eSPI lo conmuta, pero al no haber nada conectado no
//  afecta. No usar un GPIO que sí esté ocupado por otra cosa.
// ------------------------------------------------------------
#define TFT_SCLK   18
#define TFT_MOSI   23
// #define TFT_MISO 19   // ST7789 es write-only: no se usa MISO
#define TFT_CS     26    // CS lógico, NO cableado (panel sin CS)
#define TFT_DC      2
#define TFT_RST     4
#define TFT_BL     32    // Backlight — HIGH = encendido


// ------------------------------------------------------------
//  Pantalla
// ------------------------------------------------------------
#define SCREEN_WIDTH   240
#define SCREEN_HEIGHT  240


// ------------------------------------------------------------
//  Botón de configuración — GPIO0 (botón BOOT de la DevKit)
//
//  OJO: GPIO0 es strapping pin. Si se mantiene presionado
//  JUSTO al energizar, el chip entra en modo descarga y no
//  ejecuta el firmware. Por eso NO se lee al arrancar: se
//  sondea en el loop, y recién con la estación ya corriendo
//  se detecta la pulsación larga.
// ------------------------------------------------------------
#define BTN_BOOT               0
#define BTN_ACTIVE_LOW         1    // 1 = a GND al presionar
#define BTN_LONG_PRESS_MS   3000    // mantener 3 s => abre portal
#define BTN_DEBOUNCE_MS       40    // anti-rebote por tiempo
#define BTN_POLL_MS           25    // frecuencia de sondeo

// Cierre automatico del portal: por seguridad, la estación no puede
// quedar atrapada en modo configuracion para siempre. Al vencer,
// vuelve a la pantalla de lecturas sin dejar de medir.
#define PORTAL_AUTO_CLOSE_MS  1200000UL   // 20 minutos


// ------------------------------------------------------------
//  Watchdog
//
//  Dos capas independientes:
//    1. Task WDT (ESP-IDF) — dispara panic + reset si loop()
//       deja de alimentarlo.
//    2. Supervisor por esp_timer — corre en su propia tarea de
//       alta prioridad en el core 0, así que dispara aunque
//       loop() esté trabado en el core 1. Última línea de defensa.
// ------------------------------------------------------------
#define WDT_TIMEOUT_S              60
#define WDT_SUPERVISOR_TIMEOUT_S  600    // backstop absoluto


// ------------------------------------------------------------
//  TLS — verificación del certificado de la API
//
//  Misma política que la sonda: por defecto la conexión va
//  CIFRADA pero sin verificar el certificado (setInsecure()).
//  Para autenticación real del servidor, descomentar y pegar
//  el PEM del certificado raíz.
// ------------------------------------------------------------
/*  Ejemplo para un servidor con Let's Encrypt (ISRG Root X1).

    #define API_ROOT_CA \
      "-----BEGIN CERTIFICATE-----\n" \
      "MIIFazCCA1OgAwIBAgIRAIIQz7DSiON+G8Cdx...\n" \
      "-----END CERTIFICATE-----\n"
*/
// #define API_ROOT_CA  "..."   // descomentar y pegar el PEM


// ------------------------------------------------------------
//  Tiempos de red y límites de reintentos
//
//  Afinado para enlaces lentos e intermitentes (p. ej. salida a
//  Internet mediante un dispositivo 4G). Resolver DNS + abrir TCP +
//  el handshake TLS puede tardar varios segundos, así que los
//  timeouts son amplios a propósito.
// ------------------------------------------------------------
#define API_CONNECT_TIMEOUT_MS 15000   // DNS + TCP + inicio de TLS
#define API_TIMEOUT_MS         30000   // timeout total de cada POST
#define MAX_SENSOR_RETRIES      3
#define MAX_CONSECUTIVE_ERRORS  8    // errores seguidos => reinicio
#define WIFI_CONNECT_TIMEOUT_MS 25000  // espera por intento al asociar (arranque)
#define WIFI_CONNECT_QUICK_MS    8000  // intento único y acotado (ruta de reintento)
#define WIFI_MAX_ATTEMPTS       4

// Reintento persistente del envío de una lectura pendiente (en RAM).
// Se reintenta hasta que el servidor acepta, con backoff exponencial y
// tope. Así, al recuperarse el enlace, el dato pendiente se entrega sin
// esperar al próximo ciclo de lectura.
#define UPLOAD_RETRY_MIN_MS     15000UL   // primer reintento (15 s)
#define UPLOAD_RETRY_MAX_MS     300000UL  // tope del backoff (5 min)


// ------------------------------------------------------------
//  Valores por defecto de fábrica
//
//  Solo se usan la primera vez, o después de "Restaurar
//  valores de fábrica" desde el portal. Luego manda NVS.
// ------------------------------------------------------------
#define DEFAULT_DEVICE_ID     "exterior_01"
#define DEFAULT_API_URL       "https://sensor.displaysur.online/api_recibir.php"
#define DEFAULT_API_KEY       "DaBvCe5X5o64JbJvQRjkWthJA3ufAmxwAYLhc5mQ"
#define DEFAULT_INTERVAL_S    600      // 10 minutos
#define DEFAULT_WIFI_SSID     "4G-UFI-854621"
#define DEFAULT_WIFI_PASS     "12345678"


// ------------------------------------------------------------
//  Rangos de validación — fuera de esto la lectura se descarta
// ------------------------------------------------------------
#define TEMP_MIN_C   -40.0f
#define TEMP_MAX_C   125.0f
#define HUM_MIN_PCT    0.0f
#define HUM_MAX_PCT  100.0f


// ------------------------------------------------------------
//  Colores RGB565
// ------------------------------------------------------------
#define COLOR_BLACK     0x0000
#define COLOR_WHITE     0xFFFF
#define COLOR_CYAN      0x07FF
#define COLOR_GREEN     0x07E0
#define COLOR_YELLOW    0xFFE0
#define COLOR_RED       0xF800
#define COLOR_BLUE      0x001F
#define COLOR_ORANGE    0xFC00
#define COLOR_DARKGRAY  0x4208
#define COLOR_LIGHTGRAY 0xC618
