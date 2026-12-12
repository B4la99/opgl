#pragma once
// Aktionen statt fester Tasten: Spielcode fragt "jump", die Zuordnung steht in einer Datei
// (config/input.ini, per Pack ueberschreibbar) oder wird per bind() zur Laufzeit gesetzt.
//
//   [actions]
//   jump = Space, Mouse3, Pad A     ; mehrere Tasten moeglich, Namen wie SDL_GetScancodeName ("Left Shift", "F5", ...)
//   Gamepad: "Pad A", "Pad Start", "Pad DPUp", "Pad LeftShoulder" (Tasten, SDL-Namen) oder Achsen "Pad LeftX-", "Pad LeftX+",
//   "Pad LeftY-", "Pad RightX+", "Pad LeftTrigger" (Richtung per Vorzeichen; ohne Vorzeichen = positiv).

#include "core/Config.h"
#include "window/Input.h"

#include <map>
#include <string>
#include <vector>

class Actions {
public:
    void load(const Config& cfg, const std::string& section = "actions");  // fuegt hinzu / ueberschreibt
    void bind(const std::string& action, const std::string& keys);         // "W, Up, Mouse1"
    void clear() { map_.clear(); }

    bool down(const Input& in, const std::string& action) const;
    bool pressed(const Input& in, const std::string& action) const;
    // Analogwert 0..1 (Stick/Trigger stufenlos, Tasten 1). Fuer Bewegung: value("right") - value("left").
    float value(const Input& in, const std::string& action) const;

private:
    struct Key {
        SDL_Scancode scancode = SDL_SCANCODE_UNKNOWN;
        int mouse = 0;  // 1..N, 0 = Tastatur
        int padButton = -1;  // SDL_GamepadButton
        int padAxis = -1;    // SDL_GamepadAxis
        float axisSign = 1.0f;
    };
    std::map<std::string, std::vector<Key>> map_;
};
