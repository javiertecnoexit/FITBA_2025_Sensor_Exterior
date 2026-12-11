#include "button.h"
#include "config.h"


// ============================================================
//  BUTTON.CPP
// ============================================================


void Button::begin() {
    pinMode(BTN_BOOT, INPUT_PULLUP);
    _pressed        = false;
    _lastRaw        = false;
    _longPressFired = false;
    _lastChangeMs   = millis();
    _pressedAtMs    = 0;
}


ButtonEvent Button::update() {
    unsigned long now = millis();

    // Lectura física: true = botón presionado
    bool raw = (BTN_ACTIVE_LOW) ? (digitalRead(BTN_BOOT) == LOW)
                                : (digitalRead(BTN_BOOT) == HIGH);

    // Anti-rebote por tiempo: si la señal acaba de cambiar, se espera
    // a que se estabilice antes de interpretarla.
    if (raw != _lastRaw) {
        _lastChangeMs = now;
        _lastRaw      = raw;
    }
    if ((now - _lastChangeMs) < BTN_DEBOUNCE_MS) return BTN_NONE;

    ButtonEvent ev = BTN_NONE;

    if (raw != _pressed) {
        _pressed = raw;

        if (raw) {
            // Recién presionado
            _pressedAtMs    = now;
            _longPressFired = false;
        } else {
            // Recién soltado: si no llegó al umbral largo, es pulsación corta
            if (!_longPressFired && (now - _pressedAtMs) < BTN_LONG_PRESS_MS) {
                ev = BTN_SHORT_PRESS;
            }
        }
    }

    // Pulsación larga mantenida: se emite UNA sola vez
    if (_pressed && !_longPressFired &&
        (now - _pressedAtMs) >= BTN_LONG_PRESS_MS) {
        _longPressFired = true;
        ev = BTN_LONG_PRESS;
    }

    return ev;
}
