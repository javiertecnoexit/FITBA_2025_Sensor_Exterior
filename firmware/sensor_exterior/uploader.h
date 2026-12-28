#pragma once

#include <Arduino.h>
#include "settings.h"
#include "sensors.h"
#include "diagnostics.h"

// ============================================================
//  UPLOADER.H — Envío de lecturas a la API PHP
//  ESTACIÓN EXTERIOR — firmware "sensor_exterior"
//
//  POST JSON a settings.apiUrl con la estructura que ya usa el
//  backend de FITBA (contrato v3), adaptada al ambiente exterior:
//  bloque "ambient" en vez de los tres estratos, más los dos
//  canales de luz y el bloque de diagnóstico.
// ============================================================


enum UploadResult {
    UPLOAD_OK = 0,
    UPLOAD_FAIL_HTTP,
    UPLOAD_FAIL_TIMEOUT,
    UPLOAD_FAIL_NOT_CONFIGURED
};


class Uploader {
public:
    // Realiza UN intento de envío de la lectura, con timeouts amplios
    // aptos para enlaces lentos (p. ej. 4G). Devuelve true si el servidor
    // respondió 200. La política de reintentos y backoff vive en el loop
    // principal, que conserva la lectura pendiente hasta entregarla.
    bool upload(const Settings &s,
                const SensorReading &reading,
                const Diag &diag);

    // Estado del último envío, para mostrarlo en pantalla
    const char* lastResultText() const;
    int lastHttpCode() const { return _lastHttpCode; }
    uint32_t lastAttempts() const { return _lastAttempts; }

private:
    UploadResult _sendOnce(const Settings &s,
                           const SensorReading &r,
                           const Diag &d);

    void _buildJson(const Settings &s,
                    const SensorReading &r,
                    const Diag &d,
                    String &out);

    UploadResult _lastResult = UPLOAD_OK;
    int          _lastHttpCode = 0;
    uint32_t     _lastAttempts = 0;
};
