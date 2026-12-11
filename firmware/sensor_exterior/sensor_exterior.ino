// ============================================================
//  sensor_exterior.ino — Estación exterior  v1.0.0
//
//  Estación agroclimática exterior, acoplada al ecosistema de la
//  sonda de tres estratos (mismo backend/API/dashboard). Pensada
//  para una instalación remota que nadie visita en días: no puede
//  quedar colgada, y debe poder diagnosticarse y reconfigurarse sin
//  cable.
//
//  Qué mide (por lectura):
//    · temperatura y humedad del aire exterior (SHT3X)
//    · luminosidad (lux) del TSL2561
//    · canal compuesto crudo del TSL2561 (visible + infrarrojo)
//    · canal infrarrojo crudo del TSL2561
//
//  La luz se reporta con SUS DOS CANALES además del lux para poder
//  estimar la energía radiante recibida por las plantas (la relación
//  IR/total distingue luz solar directa de luz difusa).
//
//  Qué reporta además:
//    · motivos de reinicio (distingue CORTE DE LUZ de CUELGUE)
//    · contadores persistentes de cada tipo de evento
//    · memoria, uptime, señal WiFi y resultados de lectura/envío
//
//  Configuración en caliente por portal cautivo (botón BOOT 3 s),
//  guardada en NVS. Nada de reflashear para cambiar la red,
//  el ID, la API, la frecuencia o la calibración de luz.
//
//  Comandos por puerto serie (115200 baud):
//    t  autotest de sensores     i  informe de diagnóstico
//    p  abrir portal            r  reiniciar
//    f  restaurar de fábrica
// ============================================================

#include <Arduino.h>
#include <esp_system.h>

#include "config.h"
#include "settings.h"
#include "diagnostics.h"
#include "watchdog.h"
#include "sensors.h"
#include "display_ui.h"
#include "net_wifi.h"
#include "button.h"
#include "config_portal.h"
#include "uploader.h"


// ------------------------------------------------------------
//  Prototipos
//
//  Se declaran a mano a propósito: el generador automático de
//  prototipos del IDE de Arduino falla con tipos propios del
//  proyecto (SensorReading, Diag, etc.).
// ------------------------------------------------------------
void openPortal();
void handlePortalResult();
void handleButton();
void handleSerial();
void runCycle();
void refreshScreen();
void handleError(const char* msg);
void printHelp();
void printReading(const SensorReading &r);
void printDiagReport();


// ------------------------------------------------------------
//  Objetos globales
// ------------------------------------------------------------
SettingsStore store;
Settings      settings;
Counters      counters;

SensorManager sensors;
DisplayUI     display;
NetWifi       net;
Button        button;
ConfigPortal  portal;
Uploader      uploader;
Diagnostics   diag;


// ------------------------------------------------------------
//  Estado del sistema
// ------------------------------------------------------------
enum SysState {
    STATE_STARTING,     // arranque y primera conexión
    STATE_RUNNING,      // ciclo normal de lectura/envío
    STATE_PORTAL        // portal de configuración abierto
};

SysState state = STATE_STARTING;

unsigned long lastScreenMs  = 0;
unsigned long nextUploadAt  = 0;    // millis() del próximo ciclo
bool          hasReading    = false;
SensorReading lastReading;
Diag          lastDiag;
String        lastUploadText = "-";

// Errores consecutivos de LECTURA, para reinicio controlado.
//
// Solo la lectura cuenta. Un fallo de ENVÍO (API caída, sin WiFi,
// servidor en desarrollo) no es un problema de la estación: reiniciar
// no lo resuelve y solo ensucia los contadores de cuelgues. Ese caso
// se reporta y se reintenta en el próximo ciclo.
uint8_t consecutiveReadErrors = 0;


// ============================================================
//  SETUP
// ============================================================
void setup() {
    Serial.begin(115200);
    delay(300);

    Serial.println();
    Serial.println("================================================");
    Serial.printf("  %s  v%s\n", FW_NAME, FW_VERSION);
    Serial.println("  Estacion exterior");
    Serial.println("================================================");

    // --- Botón de configuración ---
    button.begin();

    // --- Watchdog: dos capas ---
    watchdog_init();

    // --- Configuración y contadores ---
    store.load(settings);

    uint8_t reason = (uint8_t)esp_reset_reason();
    store.recordBoot(reason, counters);

    Serial.printf("[BOOT] Motivo: %s (%s)\n",
                  resetReasonText(reason), resetReasonLongText(reason));
    Serial.printf("[BOOT] Arranques totales: %lu | Cortes de luz: %lu | Cuelgues: %lu\n",
                  (unsigned long)counters.bootTotal,
                  (unsigned long)counters.powerOn,
                  (unsigned long)(counters.crashPanic + counters.wdtReset));

    // --- Pantalla ---
    display.begin(settings.displayEnabled);
    display.showSplash(settings.deviceId, String(FW_VERSION));
    delay(1200);
    watchdog_kick();

    // --- Sensores ---
    if (!sensors.begin()) {
        Serial.println("[BOOT] Sensores incompletos. Se continua igualmente.");
    }
    sensors.applyCalibration(settings.tslGain, settings.tslIntegration,
                             settings.luxScale);
    watchdog_kick();

    // --- Red ---
    //
    // OJO: no se llama a net.begin() si vamos a abrir el portal.
    // net.begin() pone el driver en modo estación (lo que arranca
    // el stack de radio) y portal.begin() lo cambia a modo AP.
    // Ese cambio de modo con el driver ya corriendo es justo donde
    // el equipo se colgaba.
    if (!store.isConfigured(settings)) {
        Serial.println("[BOOT] Sin SSID configurado. Abriendo portal.");
        Serial.println("[BOOT] La estacion sigue midiendo con el portal abierto.");
        openPortal();
    } else {
        net.begin(settings);
        net.connect();
    }

    // El primer ciclo corre SIEMPRE, haya o no WiFi y esté o no el
    // portal abierto. La estación tiene que poder verificarse aunque
    // la API todavía no exista.
    state = STATE_RUNNING;
    nextUploadAt = millis();

    diag.capture(lastDiag, counters, net.rssi(), net.ip());
    refreshScreen();

    Serial.println("[BOOT] Inicializacion completa.");
    printHelp();
    watchdog_kick();
}


// ============================================================
//  LOOP
//
//  IMPORTANTE: el portal de configuración NO frena las mediciones.
//  La estación sigue midiendo y mostrando datos aunque esté abierta,
//  y aunque no haya WiFi ni API. Una estación que deja de medir
//  porque falta configuración no sirve para verificarla.
// ============================================================
void loop() {
    watchdog_kick();
    unsigned long now = millis();

    handleSerial();
    handleButton();

    // --- Portal: se atiende en paralelo, sin frenar el ciclo ---
    if (portal.running()) {
        portal.handle();
        handlePortalResult();
    }

    // --- Ciclo de lectura y envío: corre SIEMPRE ---
    // Comparación con resta firmada: millis() se desborda a los
    // ~49.7 días y un ">=" directo dejaría de disparar el ciclo.
    if ((long)(now - nextUploadAt) >= 0) {
        runCycle();
        nextUploadAt = millis() + settings.intervalS * 1000UL;
    }

    // --- Pantalla (cada 5 s) ---
    if (now - lastScreenMs >= 5000) {
        lastScreenMs = now;
        refreshScreen();
    }

    delay(50);
}


// ============================================================
//  runCycle() — un ciclo completo de lectura y envío
// ============================================================
void runCycle() {
    Serial.println();
    Serial.println("[CICLO] Iniciando ciclo de lectura...");

    // 1. Leer sensores
    SensorReading r = sensors.readAll();
    watchdog_kick();

    if (!r.valid) {
        counters.readFail++;
        store.saveCounters(counters);
        consecutiveReadErrors++;
        Serial.println("[CICLO] Lectura invalida.");
        handleError("Lectura invalida");
        return;
    }

    lastReading = r;
    hasReading  = true;
    counters.readOk++;
    consecutiveReadErrors = 0;

    printReading(r);

    // 2. Enviar. Si falla, NO es un error de la estación: se registra y
    // se reintenta en el próximo ciclo sin reiniciar el equipo.
    diag.capture(lastDiag, counters, net.rssi(), net.ip());

    if (!net.ensureConnected()) {
        counters.uploadFail++;
        lastUploadText = "Sin WiFi";
        Serial.println("[CICLO] Sin WiFi: no se puede enviar. La medicion es valida igual.");
    } else if (uploader.upload(settings, r, lastDiag)) {
        counters.uploadOk++;
        lastUploadText = "OK";
        Serial.println("[CICLO] Envio correcto.");
    } else {
        counters.uploadFail++;
        lastUploadText = uploader.lastResultText();
        Serial.printf("[CICLO] Envio fallido (%s). No es critico: la estacion sigue midiendo.\n",
                      lastUploadText.c_str());
    }

    store.saveCounters(counters);
    watchdog_kick();

    Serial.printf("[CICLO] Fin. Estado del envio: %s\n", lastUploadText.c_str());

    refreshScreen();
}


// ------------------------------------------------------------
//  handleError()
// ------------------------------------------------------------
void handleError(const char* msg) {
    Serial.printf("[ERROR] %s (lecturas fallidas consecutivas: %u/%u)\n",
                  msg, consecutiveReadErrors, MAX_CONSECUTIVE_ERRORS);

    if (consecutiveReadErrors >= MAX_CONSECUTIVE_ERRORS) {
        Serial.println("[ERROR] Los sensores no responden. Reinicio controlado.");
        Serial.flush();
        delay(500);
        ESP.restart();
    }

    watchdog_kick();
}


// ============================================================
//  Botón BOOT
//
//  · Pulsación corta  -> alterna pantalla de diagnóstico
//  · Pulsación 3 s    -> abre el portal de configuración
//
//  El módulo Button solo detecta el gesto y emite un evento; acá
//  se decide qué hacer con él.
// ============================================================
void handleButton() {
    ButtonEvent ev = button.update();

    if (ev == BTN_SHORT_PRESS) {
        static bool diagView = false;
        diagView = !diagView;
        diag.capture(lastDiag, counters, net.rssi(), net.ip());
        if (diagView) display.showDiagnostics(lastDiag, net.ip(), net.rssi());
        else          refreshScreen();
    } else if (ev == BTN_LONG_PRESS) {
        openPortal();
    }
}


// ============================================================
//  Portal de configuración
// ============================================================
void openPortal() {
    if (portal.running()) return;

    diag.capture(lastDiag, counters, net.rssi(), net.ip());
    portal.begin(settings, lastDiag);
    state = STATE_PORTAL;
    refreshScreen();
}


void handlePortalResult() {
    if (portal.hasNewSettings()) {
        settings = portal.result();
        store.save(settings);
        Serial.println("[PORTAL] Configuracion guardada. Reiniciando...");
        portal.stop();
        delay(300);
        ESP.restart();
    }

    if (portal.wantsFactoryReset()) {
        Serial.println("[PORTAL] Restaurando valores de fabrica...");
        store.factoryReset();
        portal.stop();
        delay(300);
        ESP.restart();
    }

    if (portal.wantsReboot()) {
        Serial.println("[PORTAL] Reiniciando por pedido del usuario...");
        portal.stop();
        delay(300);
        ESP.restart();
    }

    // Cerrar el portal NO reinicia ni detiene las mediciones: la
    // estación simplemente vuelve a la pantalla de lecturas.
    if (portal.wantsClose()) {
        Serial.println("[PORTAL] Portal cerrado. La estacion sigue midiendo.");
        portal.stop();
        state = STATE_RUNNING;
        refreshScreen();
    }
}


// ============================================================
//  Pantalla
// ============================================================
void refreshScreen() {
    diag.capture(lastDiag, counters, net.rssi(), net.ip());

    // Mantener al día lo que muestra el portal, tanto si la pantalla
    // está encendida como si no: /status tiene que ver las lecturas.
    portal.updateDiag(lastDiag);
    portal.updateReading(lastReading, hasReading);

    if (!settings.displayEnabled) return;

    // También con resta firmada, por el mismo motivo de desborde.
    unsigned long untilNext = nextUploadAt - millis();
    uint32_t remaining = ((long)untilNext > 0)
                       ? (uint32_t)(untilNext / 1000UL)
                       : 0;

    // Con el portal abierto se muestran AMBAS cosas: los datos de
    // conexión para poder configurar, y las lecturas en vivo para
    // poder verificar que los sensores funcionan.
    if (portal.running()) {
        display.showPortal(portal.apSsid(), portal.apIP().toString(),
                           lastReading, hasReading, lastDiag, remaining);
        return;
    }

    display.showReading(lastReading, lastDiag, net.isConnected(),
                        lastUploadText, remaining);
}


// ============================================================
//  Comandos por puerto serie
// ============================================================
void printHelp() {
    Serial.println();
    Serial.println("  Comandos serie:");
    Serial.println("    t  autotest de sensores");
    Serial.println("    i  informe de diagnostico");
    Serial.println("    p  abrir portal de configuracion");
    Serial.println("    r  reiniciar");
    Serial.println("    f  restaurar valores de fabrica");
    Serial.println();
}


void printReading(const SensorReading &r) {
    Serial.println("[CICLO] Lectura:");
    Serial.printf("   Ambiente  T=%6.2f C  H=%5.2f %%\n",
                  r.temperature, r.humidity);
    Serial.printf("   Luz: %lu lux | compuesta(CH0)=%u | infrarroja(CH1)=%u\n",
                  (unsigned long)r.lux, r.full, r.ir);
    if (r.saturated) {
        Serial.printf("   [AVISO] sensor de luz saturado (rango: ganancia %s, integracion %u)\n",
                      r.gainUsed ? "16x" : "1x", r.integUsed);
    }
}


void printDiagReport() {
    diag.capture(lastDiag, counters, net.rssi(), net.ip());
    Serial.println();
    Serial.println("=============== DIAGNOSTICO ===============");
    Serial.printf("  Firmware        : %s v%s\n", FW_NAME, FW_VERSION);
    Serial.printf("  Device ID       : %s\n", settings.deviceId.c_str());
    Serial.printf("  Uptime          : %lu s\n", (unsigned long)lastDiag.uptimeS);
    Serial.printf("  Reset           : %s (%s)\n",
                  resetReasonText(lastDiag.resetReason),
                  resetReasonLongText(lastDiag.resetReason));
    Serial.println("  --- Contadores persistentes ---");
    Serial.printf("  Arranques totales : %lu\n", (unsigned long)lastDiag.bootTotal);
    Serial.printf("  Cortes de luz     : %lu\n", (unsigned long)lastDiag.powerOn);
    Serial.printf("  Brownout          : %lu\n", (unsigned long)lastDiag.brownout);
    Serial.printf("  Reinicios SW      : %lu\n", (unsigned long)lastDiag.swReset);
    Serial.printf("  Cuelgues (panic)  : %lu\n", (unsigned long)lastDiag.crashPanic);
    Serial.printf("  Cuelgues (WDT)    : %lu\n", (unsigned long)lastDiag.wdtReset);
    Serial.printf("  Otros             : %lu\n", (unsigned long)lastDiag.unknownReset);
    Serial.println("  --- Operacion ---");
    Serial.printf("  Lecturas OK/fallo : %lu / %lu\n",
                  (unsigned long)lastDiag.readOk, (unsigned long)lastDiag.readFail);
    Serial.printf("  Envios OK/fallo   : %lu / %lu\n",
                  (unsigned long)lastDiag.uploadOk, (unsigned long)lastDiag.uploadFail);
    Serial.println("  --- Sistema ---");
    Serial.printf("  Heap libre        : %lu (min %lu, bloque %lu)\n",
                  (unsigned long)lastDiag.freeHeap,
                  (unsigned long)lastDiag.minFreeHeap,
                  (unsigned long)lastDiag.maxAllocBlock);
    Serial.printf("  WiFi              : %s  IP %s  RSSI %ld dBm\n",
                  net.isConnected() ? "conectado" : "desconectado",
                  net.ip().c_str(), (long)net.rssi());
    Serial.printf("  Intervalo         : %lu s\n", (unsigned long)settings.intervalS);
    Serial.println("===========================================");
    Serial.println();
}


void handleSerial() {
    while (Serial.available()) {
        char c = Serial.read();
        switch (c) {
            case 't': case 'T':
                sensors.selfTest();
                break;

            case 'i': case 'I':
                printDiagReport();
                break;

            case 'p': case 'P':
                openPortal();
                break;

            case 'r': case 'R':
                Serial.println("[SERIE] Reiniciando...");
                Serial.flush();
                delay(200);
                ESP.restart();
                break;

            case 'f': case 'F':
                Serial.println("[SERIE] Restaurando valores de fabrica...");
                store.factoryReset();
                Serial.flush();
                delay(200);
                ESP.restart();
                break;

            case '\n': case '\r': case ' ':
                break;

            default:
                printHelp();
                break;
        }
    }
}
