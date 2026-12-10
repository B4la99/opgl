#pragma once

#include <glm/glm.hpp>

#include <vector>

struct AABB {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};

    glm::vec3 center() const { return (min + max) * 0.5f; }
    glm::vec3 half() const { return (max - min) * 0.5f; }
    static AABB fromCenterHalf(const glm::vec3& c, const glm::vec3& h) { return AABB{c - h, c + h}; }
};

// Strahl gegen Box (Slab-Methode). tOut = Abstand entlang d (d sollte Laenge 1 haben).
// Liegt der Ursprung in der Box, ist tOut = 0.
bool rayAABB(const glm::vec3& origin, const glm::vec3& dir, const AABB& box, float maxT, float& tOut,
             glm::vec3* normal = nullptr);

struct RayHit {
    float t = 0.0f;
    glm::vec3 normal{0.0f};
    int box = -1;
};

struct MoveResult {
    bool hitX = false;
    bool hitY = false;
    bool hitZ = false;
    bool landed = false;       // von oben auf etwas aufgesetzt
    bool hitCeiling = false;   // von unten gegen etwas gestossen
    glm::vec3 wallNormal{0.0f};  // horizontale Normale der beruehrten Wand (zeigt vom Hindernis weg), Laenge 1 oder 0

    bool hitWall() const { return hitX || hitZ; }
};

// Statische Welt aus achsenparallelen Boxen.
class StaticWorld {
public:
    std::vector<AABB> boxes;

    bool raycast(const glm::vec3& origin, const glm::vec3& dir, float maxT, RayHit& hit) const;

    // Bewegt eine Box (Mittelpunkt + halbe Ausmasse) um `delta` und schiebt sie aus Hindernissen.
    // Achsenweise (X, Z, dann Y) und in kleinen Teilschritten, damit nichts durchtunnelt.
    MoveResult move(glm::vec3& center, const glm::vec3& half, const glm::vec3& delta) const;

    bool overlaps(const AABB& box) const;
};
