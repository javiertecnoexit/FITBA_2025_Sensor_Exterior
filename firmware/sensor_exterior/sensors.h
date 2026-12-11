#pragma once

#include <Arduino.h>
#include <Wire.h>
#include "config.h"

// ============================================================
//  SENSORS.H — Ambiente exterior + luz
//  ESTACIÓN EXTERIOR — firmware "sensor_exterior"
//
//  Comunicación I2C directa, sin librerías de terceros:
//  menos dependencias, más control sobre reintentos y validación.
//
//  Único bus I2C0 (GPIO 21/22):
//      SHT3X   @ 0x44   temperatura y humedad del aire exterior
//      TSL2561 @ 0x39   luz (ADD flotante)
//
//  TSL2561 — las TRES medidas pedidas (aprovechando sus dos canales):
//      · lux  : luminosidad calculada (CH0, CH1 + tabla TAOS)
//      · full : canal compuesto / broadband (CH0) -> visible + IR
//      · ir   : canal infrarrojo (CH1)
//
//  Para una estación por fuera del invernadero, `full` e `ir`
//  permiten estimar la ENERGÍA recibida por las plantas: la
//  relación IR/total distingue luz solar directa de luz difusa
//  y da una idea de la carga radiante, no solo del lux.
// ============================================================


struct SensorReading {
    // Temperatura (°C) y humedad relativa (%) del aire exterior
    float    temperature;
    float    humidity;

    // Luz — tres medidas
    uint32_t lux;          // luminosidad calculada
    uint16_t full;         // CH0: compuesta (visible + infrarrojo)
    uint16_t ir;           // CH1: infrarrojo

    // Estado de la medición de luz
    bool     saturated;    // algún canal a tope (65535)
    uint8_t  gainUsed;     // ganancia efectivamente usada
    uint8_t  integUsed;    // tiempo de integración efectivamente usado

    // Validez global de la lectura (exige SHT3X correcto)
    bool     valid;

    // Cuántos reintentos hizo falta por sensor
    uint8_t  retriesUsed;
};


class SensorManager {
public:
    SensorManager();

    // Inicializa el bus y verifica que SHT3X y TSL2561 respondan.
    // Retorna true si todo quedó listo.
    bool begin();

    // Aplica la calibración guardada en Settings (ganancia,
    // tiempo de integración y factor de lux).
    void applyCalibration(uint8_t gain, uint8_t integration, float luxScale);

    // Toma la lectura completa (ambiente + luz).
    SensorReading readAll();

    // Comprobación puntual de un sensor por dirección (para autotest)
    bool probeI2C(TwoWire &bus, uint8_t address);

    // Autotest completo: escanea el bus e informa por serie.
    // No rompe el estado normal: sirve para verificar una unidad.
    void selfTest();

    bool isReady() const { return _ready; }

private:
    bool _ready;
    uint8_t _gain;        // 0 = 1x, 1 = 16x
    uint8_t _integration; // 0 = 13.7ms, 1 = 101ms, 2 = 402ms
    float   _luxScale;

    // ---- SHT3X ----
    bool _readSHT3X(TwoWire &bus, uint8_t address, const char* name,
                    float &temp, float &hum);
    bool _parseSHT3X(const uint8_t* data, float &temp, float &hum);
    bool _validateSHT3X(float temp, float hum);

    // ---- TSL2561 ----
    bool     _tslBegin();
    void     _tslWrite(uint8_t reg, uint8_t value);
    uint16_t _tslRead16(uint8_t reg);
    void     _tslConfigure();
    uint32_t _calcLux(uint16_t ch0, uint16_t ch1) const;
    bool     _readTSL2561(SensorReading &out);

    // Escanea un bus I2C y lista las direcciones encontradas
    void _scanBus(TwoWire &bus, const char* busName);
};
