#pragma once
// Aktionen statt fester Tasten: Spielcode fragt "jump", die Zuordnung steht in einer Datei
// (config/input.ini, per Pack ueberschreibbar) oder wird per bind() zur Laufzeit gesetzt.
//
//   [actions]
//   jump = Space, Mouse3        ; mehrere Tasten moeglich, Namen wie SDL_GetScancodeName ("Left Shift", "F5", ...)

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

private:
    struct Key {
        SDL_Scancode scancode = SDL_SCANCODE_UNKNOWN;
        int mouse = 0;  // 1..N, 0 = Tastatur
    };
    std::map<std::string, std::vector<Key>> map_;
};
