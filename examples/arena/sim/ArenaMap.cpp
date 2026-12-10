#include "arena/sim/ArenaMap.h"

#include "core/Config.h"

namespace arena {

void ArenaMap::rebuildWorld() {
    world.boxes.clear();
    for (const MapBox& b : boxes) world.boxes.push_back(b.bounds);
}

bool ArenaMap::parse(const std::string& text, ArenaMap& out, std::string& error) {
    Config cfg;
    cfg.parse(text);

    out.boxes.clear();
    out.spawns.clear();
    out.spawnYaw.clear();

    if (const Config::Section* m = cfg.find("map")) {
        out.title = m->getString("name", "");
        out.sky = m->getVec3("sky", out.sky);
    }

    for (const Config::Section* s : cfg.withPrefix("box")) {
        // Sections "box" und "box <name>", aber nicht z.B. "boxing"
        if (s->name.size() > 3 && s->name[3] != ' ') continue;
        MapBox b;
        const glm::vec3 pos = s->getVec3("pos", glm::vec3(0.0f));
        const glm::vec3 size = glm::max(s->getVec3("size", glm::vec3(1.0f)), glm::vec3(0.01f));
        b.bounds = AABB::fromCenterHalf(pos, size * 0.5f);
        b.color = s->getVec3("color", glm::vec3(1.0f));
        b.texture = s->getString("texture", "");
        b.uvScale = s->getFloat("uv_scale", 0.5f);
        out.boxes.push_back(std::move(b));
    }

    for (const Config::Section& s : cfg.sections()) {
        if (s.name != "spawn") continue;
        out.spawns.push_back(s.getVec3("pos", glm::vec3(0.0f, 0.1f, 0.0f)));
        out.spawnYaw.push_back(s.getFloat("yaw", 0.0f));
    }

    if (out.boxes.empty()) {
        error = "Karte enthaelt keine Boxen";
        return false;
    }
    if (out.spawns.empty()) {
        out.spawns.push_back(glm::vec3(0.0f, 0.1f, 0.0f));
        out.spawnYaw.push_back(0.0f);
    }
    out.rebuildWorld();
    return true;
}

bool ArenaMap::load(const AssetFiles& assets, const std::string& file, ArenaMap& out, std::string& error) {
    std::string text;
    if (!assets.readText(file, text)) {
        error = "Karte nicht gefunden: " + file;
        return false;
    }
    out = ArenaMap{};
    out.file = file;
    return parse(text, out, error);
}

}  // namespace arena
