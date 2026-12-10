#include "window/Actions.h"

#include "core/Log.h"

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
    for (const Key& k : it->second)
        if (k.mouse > 0 ? in.mouseDown(k.mouse) : in.down(k.scancode)) return true;
    return false;
}

bool Actions::pressed(const Input& in, const std::string& action) const {
    const auto it = map_.find(action);
    if (it == map_.end()) return false;
    for (const Key& k : it->second)
        if (k.mouse > 0 ? in.mousePressed(k.mouse) : in.pressed(k.scancode)) return true;
    return false;
}
