#pragma once

#include <glm/glm.hpp>

#include <string>
#include <utility>
#include <vector>

// INI-aehnliche Textdateien (wie osu skin.ini):
//
//   ; Kommentar (oder #)
//   [section name]
//   key = value
//   pos = 1.5, 0, -3
//
// Gleiche Section-Namen duerfen mehrfach vorkommen (z.B. viele [box ...]).
class Config {
public:
    struct Section {
        std::string name;
        std::vector<std::pair<std::string, std::string>> entries;

        bool has(const std::string& key) const;
        std::string getString(const std::string& key, const std::string& def = "") const;
        float getFloat(const std::string& key, float def = 0.0f) const;
        int getInt(const std::string& key, int def = 0) const;
        bool getBool(const std::string& key, bool def = false) const;
        glm::vec3 getVec3(const std::string& key, const glm::vec3& def = glm::vec3(0.0f)) const;
    };

    // Zeilen, die nicht gelesen werden koennen, werden uebersprungen (Rueckgabe: Anzahl)
    int parse(const std::string& text);

    const std::vector<Section>& sections() const { return sections_; }
    std::vector<Section>& sections() { return sections_; }  // z.B. fuer Szenen-Zusammenfuehrung (Patch)
    const Section* find(const std::string& name) const;                  // erste Section mit diesem Namen
    std::vector<const Section*> withPrefix(const std::string& prefix) const;  // z.B. "box "

    // Kurzformen fuer die erste Section mit diesem Namen
    float getFloat(const std::string& section, const std::string& key, float def) const;
    int getInt(const std::string& section, const std::string& key, int def) const;
    bool getBool(const std::string& section, const std::string& key, bool def) const;
    std::string getString(const std::string& section, const std::string& key, const std::string& def) const;
    glm::vec3 getVec3(const std::string& section, const std::string& key, const glm::vec3& def) const;

private:
    std::vector<Section> sections_;
};
