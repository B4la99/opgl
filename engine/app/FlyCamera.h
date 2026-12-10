#pragma once
// Optionale Freiflug-Kamera. Gehoert nicht zur App: wer eine andere Kamera will, nimmt sie nicht.
// Benutzt nur Aktionsnamen (forward, back, left, right, up, down, fast, mouse_toggle) aus config/input.ini.

#include "app/App.h"

struct FlyCamera {
    float mouseSensitivity = 0.0025f;
    float fastFactor = 3.0f;
    bool captured = false;

    void update(App& app);
};
