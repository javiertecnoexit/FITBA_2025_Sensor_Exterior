#pragma once

#include <Arduino.h>

// ============================================================
//  BUTTON.H — Botón de configuración (GPIO0 / BOOT)
//  ESTACIÓN EXTERIOR — firmware "sensor_exterior"
//
//  El botón se SONDEA en runtime, nunca en setup(). GPIO0 es
//  strapping pin: si se mantiene presionado AL ENERGIZAR, el chip
//  entra en modo descarga y este firmware ni siquiera arranca.
//  Para abrir el portal hay que presionarlo con la estación ya
//  encendida.
//
//  Este módulo solo detecta el gesto y EMITE UN EVENTO; no decide
//  qué hacer. Así el .ino mantiene el control y la lógica es
//  testeable por separado.
//
//    · update() -> BTN_SHORT_PRESS   pulsación corta (soltar antes de 3 s)
//    · update() -> BTN_LONG_PRESS    pulsación larga (mantener 3 s)
//    · update() -> BTN_NONE          nada nuevo
// ============================================================


enum ButtonEvent {
    BTN_NONE = 0,
    BTN_SHORT_PRESS,
    BTN_LONG_PRESS
};


class Button {
public:
    // Configura el pin como entrada con pull-up.
    void begin();

    // Sondea el botón (anti-rebote por tiempo). Devuelve el evento
    // detectado desde la última llamada, o BTN_NONE. Llamar cada
    // BTN_POLL_MS.
    ButtonEvent update();

    // ¿Está presionado ahora mismo?
    bool isPressed() const { return _pressed; }

private:
    bool          _pressed       = false;  // estado estable actual
    bool          _lastRaw       = false;  // última lectura sin filtrar
    unsigned long _lastChangeMs  = 0;
    unsigned long _pressedAtMs   = 0;
    bool          _longPressFired = false;
};
