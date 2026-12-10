#pragma once

#include "arena/sim/Sim.h"

#include <cstdint>

namespace arena {

// Einfaches Bot-Gehirn: erzeugt jeden Tick eine InputCmd (nur auf dem Host).
// Es bekommt dieselben Mittel wie ein Mensch: Tasten und Blickrichtung.
class BotBrain {
public:
    explicit BotBrain(uint32_t seed) : rng_(seed * 2654435761u + 12345u) {}

    // self = eigener Zustand, target = naechster Gegner (oder nullptr)
    InputCmd think(const PlayerState& self, const PlayerState* target, const StaticWorld& world,
                   const SimParams& params, uint32_t seq);

private:
    float rand01();

    uint32_t rng_;
    float strafeDir_ = 1.0f;
    float strafeTimer_ = 0.0f;
    float jumpTimer_ = 1.0f;
    float dashTimer_ = 2.0f;
    float stuckTimer_ = 0.0f;
    float wanderYaw_ = 0.0f;
    float wanderTimer_ = 0.0f;
    glm::vec3 lastPos_{0.0f};
    float yaw_ = 0.0f;
};

}  // namespace arena
