#pragma once

#include "arena/sim/ArenaMap.h"
#include "arena/sim/Types.h"
#include "resources/AssetFiles.h"
#include "core/Config.h"

#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace arena {

// Alles, was aus Dateien kommt: Packs, Konfigurationen, Karten.
// Gemeinsam genutzt vom Spiel-Client und vom Dedicated Server.
class GameData {
public:
    // Sucht den Projektordner (der mit assets/base) ab `startDir` aufwaerts und haengt die Packs ein
    bool load(const std::filesystem::path& startDir, std::string& error);

    // Packs und Konfigurationen neu einlesen (Karten-Cache wird geleert)
    bool reload(std::string& error);

    const AssetFiles& assets() const { return assets_; }
    const SimParams& params() const { return params_; }
    const Config& match() const { return match_; }
    const Config& client() const { return client_; }
    const std::filesystem::path& root() const { return root_; }

    // Karte laden (gecached). nullptr, wenn nicht vorhanden oder fehlerhaft.
    const ArenaMap* map(const std::string& file);

private:
    bool readConfig(const char* name, Config& out) const;

    std::filesystem::path root_;
    AssetFiles assets_;
    Config match_, client_, movement_, weapons_;
    SimParams params_;
    std::map<std::string, std::unique_ptr<ArenaMap>> maps_;
};

}  // namespace arena
