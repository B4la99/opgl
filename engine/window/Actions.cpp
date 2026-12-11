#include "window/Actions.h"

#include "core/Log.h"

#include <cctype>
#include <cstdlib>

namespace {
std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t") - a + 1);
}
}  // namespace

void Actions::bind(const std::string& action, const std::string& keys) {
    std::vector<Key> list;
    size_t start = 0;
    while (start <= keys.size()) {
        size_t comma = keys.find(',', start);
        if (comma == std::string::npos) comma = keys.size();
        const std::string name = trim(keys.substr(start, comma - start));
        start = comma + 1;
        if (name.empty()) continue;
        Key k;
        if (name.rfind("Pad ", 0) == 0) {
            std::string pn = trim(name.substr(4));
            if (!pn.empty() && (pn.back() == '+' || pn.back() == '-')) {
                k.axisSign = pn.back() == '-' ? -1.0f : 1.0f;
                pn.pop_back();
            }
            for (char& ch : pn) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            const SDL_GamepadAxis ax = SDL_GetGamepadAxisFromString(pn.c_str());
            if (ax != SDL_GAMEPAD_AXIS_INVALID) k.padAxis = ax;
            else {
                const SDL_GamepadButton bt = SDL_GetGamepadButtonFromString(pn.c_str());
                if (bt != SDL_GAMEPAD_BUTTON_INVALID) k.padButton = bt;
            }
            if (k.padAxis < 0 && k.padButton < 0) {
                LOG_WARN("Aktion '%s': unbekannte Gamepad-Eingabe '%s'", action.c_str(), name.c_str());
                continue;
            }
            list.push_back(k);
            continue;
        }
        if (name.rfind("Mouse", 0) == 0) {
            k.mouse = std::atoi(name.c_str() + 5);
        } else {
            k.scancode = SDL_GetScancodeFromName(name.c_str());
        }
        if (k.mouse <= 0 && k.scancode == SDL_SCANCODE_UNKNOWN) {
            LOG_WARN("Aktion '%s': unbekannte Taste '%s'", action.c_str(), name.c_str());
            continue;
        }
        list.push_back(k);
    }
    map_[action] = std::move(list);
}

void Actions::load(const Config& cfg, const std::string& section) {
    for (const Config::Section& s : cfg.sections())
        if (s.name == section)
            for (const auto& kv : s.entries) bind(kv.first, kv.second);
}

bool Actions::down(const Input& in, const std::string& action) const {
    const auto it = map_.find(action);
    if (it == map_.end()) return false;
    for (const Key& k : it->second) {
        if (k.padButton >= 0) {
            if (in.padDown(static_cast<SDL_GamepadButton>(k.padButton))) return true;
        } else if (k.padAxis >= 0) {
            if (in.padAxis(static_cast<SDL_GamepadAxis>(k.padAxis)) * k.axisSign > 0.5f) return true;
        } else if (k.mouse > 0 ? in.mouseDown(k.mouse) : in.down(k.scancode)) {
            return true;
        }
    }
    return false;
}

bool Actions::pressed(const Input& in, const std::string& action) const {
    const auto it = map_.find(action);
    if (it == map_.end()) return false;
    for (const Key& k : it->second) {
        if (k.padButton >= 0) {
            if (in.padPressed(static_cast<SDL_GamepadButton>(k.padButton))) return true;
        } else if (k.padAxis >= 0) {
            continue;  // Achsen kennen kein "gerade gedrueckt"
        } else if (k.mouse > 0 ? in.mousePressed(k.mouse) : in.pressed(k.scancode)) {
            return true;
        }
    }
    return false;
}

float Actions::value(const Input& in, const std::string& action) const {
    const auto it = map_.find(action);
    if (it == map_.end()) return 0.0f;
    float best = 0.0f;
    for (const Key& k : it->second) {
        float v = 0.0f;
        if (k.padAxis >= 0) v = in.padAxis(static_cast<SDL_GamepadAxis>(k.padAxis)) * k.axisSign;
        else if (k.padButton >= 0) v = in.padDown(static_cast<SDL_GamepadButton>(k.padButton)) ? 1.0f : 0.0f;
        else v = (k.mouse > 0 ? in.mouseDown(k.mouse) : in.down(k.scancode)) ? 1.0f : 0.0f;
        if (v > best) best = v;
    }
    return best;
}
