#pragma once

#include <Arduino.h>
#include "settings.h"

// ============================================================
//  NET_WIFI.H — Conexión WiFi en modo estación
//  ESTACIÓN EXTERIOR — firmware "sensor_exterior"
//
//  Objetivo: que la estación SIEMPRE termine conectada, aunque la
//  red esté caída cuando ella arranca. Si se corta la luz y
//  vuelve, el router puede tardar más que la estación en levantar.
//  Por eso hay reintentos con espera progresiva.
// ============================================================


class NetWifi {
public:
    // Configura el SSID/clave. No conecta todavía.
    void begin(const Settings &s);

    // Intenta conectar con reintentos y backoff.
    // Retorna true si quedó conectada.
    bool connect();

    // Reconecta solo si se perdió la conexión.
    bool ensureConnected();

    // Intento ÚNICO y acotado de reconexión (sin esperas largas). Para la
    // ruta de reintento de envío, donde el backoff lo maneja el planificador:
    // evita congelar el equipo si el hotspot está caído.
    bool connectQuick();

    bool    isConnected() const;
    int32_t rssi() const;      // 0 si no hay conexión
    String  ip() const;
    String  ssid() const;

    // Veces que se reconectó desde el arranque (para diagnóstico)
    uint32_t reconnectCount() const { return _reconnects; }

private:
    String   _ssid;
    String   _pass;
    uint32_t _reconnects = 0;
    bool     _wasConnected = false;
};
