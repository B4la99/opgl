#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Alle Ressourcen liegen als lose Dateien in Ordnern ("Packs"), wie bei Minecraft-Resource-Packs
// oder osu-Skins. Spaetere Packs ueberschreiben fruehere: liegt `textures/ground.png` im Pack
// "mein-skin", wird sie statt der Datei aus `assets/base` geladen.
//
// Namen sind relative Pfade mit "/" (z.B. "models/character.glb").
class AssetFiles {
public:
    // Haengt einen Ordner mit hoechster Prioritaet an
    bool mount(const std::filesystem::path& dir);

    // Haengt jeden Unterordner von `packsDir` in alphabetischer Reihenfolge an.
    // Ordner, deren Name mit '_' oder '.' beginnt, werden uebersprungen (= deaktivierte Packs).
    int mountPacks(const std::filesystem::path& packsDir);

    void clear() { roots_.clear(); }

    bool exists(const std::string& name) const;
    bool resolve(const std::string& name, std::filesystem::path& out) const;
    bool readBytes(const std::string& name, std::vector<uint8_t>& out) const;
    bool readText(const std::string& name, std::string& out) const;
    // Alle Schichten einer Datei, niedrigste Prioritaet zuerst (fuer Patches, die Dateien zusammenfuehren statt ersetzen)
    std::vector<std::string> readTextLayers(const std::string& name) const;

    // Dateien in einem Unterordner ueber alle Packs (ohne Duplikate), z.B. list("maps", ".map")
    std::vector<std::string> list(const std::string& dir, const std::string& extension = "") const;

    const std::vector<std::filesystem::path>& roots() const { return roots_; }

    // Sucht von `start` aus nach oben einen Ordner, der "assets/base" enthaelt. Gibt dessen Elternordner zurueck.
    static bool findProjectRoot(const std::filesystem::path& start, std::filesystem::path& out);

private:
    static bool safeName(const std::string& name);

    std::vector<std::filesystem::path> roots_;  // Index 0 = niedrigste Prioritaet
};
