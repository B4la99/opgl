#pragma once

#include "resources/AssetFiles.h"
#include "physics/Collision.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace arena {

// Eine Box der Karte: Kollision und Aussehen in einem
struct MapBox {
    AABB bounds;
    glm::vec3 color{1.0f};
    std::string texture;   // Name unter textures/ (ohne Endung), leer = keine
    float uvScale = 0.5f;  // Texturwiederholungen pro Meter
};

// Karte aus einer Textdatei (maps/<name>.map):
//
//   [map]
//   name = Arena 01
//   sky = 0.45, 0.65, 0.90
//
//   [box ground]
//   pos = 0, -0.5, 0       ; Mittelpunkt
//   size = 60, 1, 60       ; volle Ausmasse
//   color = 0.4, 0.6, 0.4
//   texture = ground
//
//   [spawn]
//   pos = 5, 0.1, 5
//   yaw = 1.57
struct ArenaMap {
    std::string file;  // z.B. "maps/arena01.map"
    std::string title;
    glm::vec3 sky{0.45f, 0.65f, 0.9f};
    std::vector<MapBox> boxes;
    std::vector<glm::vec3> spawns;
    std::vector<float> spawnYaw;
    StaticWorld world;  // aus boxes abgeleitet

    // Kollisionswelt aus den Boxen bauen (nach dem Laden automatisch)
    void rebuildWorld();

    static bool load(const AssetFiles& assets, const std::string& file, ArenaMap& out, std::string& error);
    static bool parse(const std::string& text, ArenaMap& out, std::string& error);
};

}  // namespace arena
