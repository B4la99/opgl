#include "arena/sim/GameData.h"

#include "core/Log.h"

namespace arena {

bool GameData::readConfig(const char* name, Config& out) const {
    out = Config{};
    std::string text;
    const std::string file = std::string("config/") + name + ".ini";
    if (!assets_.readText(file, text)) {
        LOG_WARN("%s fehlt, Standardwerte werden benutzt", file.c_str());
        return false;
    }
    const int bad = out.parse(text);
    if (bad > 0) LOG_WARN("%s: %d unlesbare Zeile(n) uebersprungen", file.c_str(), bad);
    return true;
}

bool GameData::reload(std::string& error) {
    assets_.clear();
    maps_.clear();
    if (!assets_.mount(root_ / "assets" / "base")) {
        error = "assets/base nicht gefunden in " + root_.string();
        return false;
    }
    assets_.mountPacks(root_ / "packs");

    readConfig("match", match_);
    readConfig("client", client_);
    readConfig("movement", movement_);
    readConfig("weapons", weapons_);
    params_ = SimParams::fromConfig(movement_, weapons_);
    return true;
}

bool GameData::load(const std::filesystem::path& startDir, std::string& error) {
    if (!AssetFiles::findProjectRoot(startDir, root_)) {
        error = "Ordner assets/base nicht gefunden (gesucht ab " + startDir.string() +
                "). Starte das Spiel aus dem Projektordner oder lege assets/ neben die exe.";
        return false;
    }
    return reload(error);
}

const ArenaMap* GameData::map(const std::string& file) {
    auto it = maps_.find(file);
    if (it != maps_.end()) return it->second.get();

    auto m = std::make_unique<ArenaMap>();
    std::string error;
    if (!ArenaMap::load(assets_, file, *m, error)) {
        LOG_ERROR("%s", error.c_str());
        maps_[file] = nullptr;
        return nullptr;
    }
    const ArenaMap* raw = m.get();
    maps_[file] = std::move(m);
    return raw;
}

}  // namespace arena
