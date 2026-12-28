#include "uploader.h"
#include "config.h"
#include "watchdog.h"

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>


// ============================================================
//  UPLOADER.CPP
// ============================================================

// La política de reintentos vive en el loop principal, que conserva la
// lectura pendiente y la reintenta con backoff. Acá se hace UN intento.


const char* Uploader::lastResultText() const {
    switch (_lastResult) {
        case UPLOAD_OK:                 return "OK";
        case UPLOAD_FAIL_HTTP:          return "Error HTTP";
        case UPLOAD_FAIL_TIMEOUT:       return "Timeout";
        case UPLOAD_FAIL_NOT_CONFIGURED: return "Sin configurar";
        default:                        return "?";
    }
}


// ------------------------------------------------------------
//  upload() — un único intento de envío
//
//  Devuelve true solo si el servidor aceptó (HTTP 200). Si falla,
//  el llamador (loop principal) conserva la lectura como pendiente y
//  la reintenta más tarde con backoff: así no se pierde el dato
//  aunque el enlace esté caído un buen rato.
// ------------------------------------------------------------
bool Uploader::upload(const Settings &s,
                      const SensorReading &reading,
                      const Diag &diag) {
    _lastAttempts = 1;

    if (s.apiUrl.length() == 0) {
        _lastResult = UPLOAD_FAIL_NOT_CONFIGURED;
        Serial.println("[UPLOAD] Sin URL de API configurada.");
        return false;
    }

    watchdog_kick();

    UploadResult res = _sendOnce(s, reading, diag);
    _lastResult = res;

    if (res == UPLOAD_OK) {
        return true;
    }

    switch (res) {
        case UPLOAD_FAIL_HTTP:
            Serial.printf("[UPLOAD] El servidor respondio con error HTTP %d.\n",
                          _lastHttpCode);
            break;
        case UPLOAD_FAIL_TIMEOUT:
            Serial.println("[UPLOAD] Timeout o error de red.");
            break;
        default:
            break;
    }
    return false;
}


// ------------------------------------------------------------
//  _sendOnce()
// ------------------------------------------------------------
UploadResult Uploader::_sendOnce(const Settings &s,
                                 const SensorReading &r,
                                 const Diag &d) {
    HTTPClient http;
    http.setConnectTimeout(API_CONNECT_TIMEOUT_MS);   // amplio: apto para 4G
    http.setTimeout(API_TIMEOUT_MS);
    http.setReuse(false);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);  // tolera redirecciones

    // TLS: con API_ROOT_CA se valida el certificado del servidor;
    // sin él, HTTPClient usa setInsecure() (cifrado sin validar).
    // Ver la explicación completa en config.h.
#ifdef API_ROOT_CA
    bool began = http.begin(s.apiUrl, API_ROOT_CA);
#else
    bool began = http.begin(s.apiUrl);
#endif

    if (!began) {
        Serial.println("[UPLOAD] No se pudo iniciar la conexion HTTP.");
        return UPLOAD_FAIL_TIMEOUT;
    }

    http.addHeader("Content-Type", "application/json");

    String payload;
    _buildJson(s, r, d, payload);

    Serial.printf("[UPLOAD] Payload (%u bytes): %s\n",
                  payload.length(), payload.c_str());

    watchdog_kick();
    int code = http.POST(payload);
    http.end();
    watchdog_kick();

    _lastHttpCode = code;

    if (code == 200) return UPLOAD_OK;
    if (code < 0) {
        Serial.printf("[UPLOAD] Error de red: %s\n",
                      HTTPClient::errorToString(code).c_str());
        return UPLOAD_FAIL_TIMEOUT;
    }
    return UPLOAD_FAIL_HTTP;
}


// ------------------------------------------------------------
//  _buildJson()
//
//  Se mantiene la estructura que ya consume el backend:
//    { "device_id", "api_key", "sensor_readings": [ ... ] }
//
//  Diferencia con la sonda de tres estratos: en vez de
//  estrato_alto/medio/bajo, un único bloque "ambient" con la
//  misma forma { temperature, humidity }.
//
//  Se reporta la luz completa (los dos canales crudos del
//  TSL2561) para el análisis energético de las plantas:
//    · luminosity    — lux calculados
//    · infrared      — canal infrarrojo crudo (CH1)
//    · full_spectrum — canal compuesto crudo (CH0 = visible + IR)
//
//  timestamp lo pone el dispositivo como segundos desde el
//  arranque (no hay RTC); la hora real la asigna la base de
//  datos al recibir el registro.
// ------------------------------------------------------------
void Uploader::_buildJson(const Settings &s,
                          const SensorReading &r,
                          const Diag &d,
                          String &out) {
    JsonDocument doc;

    doc["device_id"] = s.deviceId;
    doc["api_key"]   = s.apiKey;

    JsonArray readings = doc["sensor_readings"].to<JsonArray>();
    JsonObject e       = readings.add<JsonObject>();

    // --- Ambiente exterior ---
    JsonObject amb = e["ambient"].to<JsonObject>();
    amb["temperature"] = serialized(String(r.temperature, 1));
    amb["humidity"]    = serialized(String(r.humidity,    1));

    // --- Luz: las tres medidas ---
    e["luminosity"]     = r.lux;      // lux calculados
    e["infrared"]       = r.ir;       // canal infrarrojo crudo (CH1)
    e["full_spectrum"]  = r.full;     // canal compuesto crudo (CH0)

    // Estado del sensor de luz (avisa si hubo que bajar el rango)
    JsonObject luxInfo = e["light_sensor"].to<JsonObject>();
    luxInfo["saturated"]   = r.saturated;
    luxInfo["gain"]        = r.gainUsed ? 16 : 1;
    luxInfo["integration"] = (r.integUsed == 0) ? 137 : (r.integUsed == 1 ? 1010 : 4020);
    luxInfo["scale"]       = serialized(String(s.luxScale, 3));

    // --- Tiempo (sin RTC: segundos desde el arranque) ---
    e["timestamp"] = d.uptimeS;
    e["uptime_s"]  = d.uptimeS;

    // --- Diagnóstico ---
    JsonObject dg = e["diagnostics"].to<JsonObject>();
    dg["firmware"]      = d.fwVersion;
    dg["reset_reason"]  = resetReasonText(d.resetReason);
    dg["boot_count"]    = d.bootTotal;
    dg["power_on"]      = d.powerOn;      // cortes de luz
    dg["brownout"]      = d.brownout;
    dg["crash_panic"]   = d.crashPanic;
    dg["wdt_reset"]     = d.wdtReset;
    dg["sw_reset"]      = d.swReset;
    dg["upload_ok"]     = d.uploadOk;
    dg["upload_fail"]   = d.uploadFail;
    dg["read_ok"]       = d.readOk;
    dg["read_fail"]     = d.readFail;
    dg["free_heap"]     = d.freeHeap;
    dg["min_free_heap"] = d.minFreeHeap;
    dg["rssi"]          = d.rssi;

    out = "";
    serializeJson(doc, out);
}
