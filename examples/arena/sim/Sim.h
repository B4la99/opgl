#pragma once

#include "arena/sim/Types.h"

#include <vector>

namespace arena {

// Ein Spieler-Schritt: Bewegung, Wandlauf, Dash und Kampf-Timer.
// Reine Funktion von (Zustand, Eingabe, Welt, Parameter): Host und Client rechnen identisch,
// dadurch klappt Client-Side-Prediction. Treffer/Schaden werden NICHT hier entschieden, sondern
// nur als `events` gemeldet (der Host wertet sie aus).
void stepPlayer(PlayerState& s, const InputCmd& in, const StaticWorld& world, const SimParams& params,
                std::vector<SimEvent>* events);

// Frischer, lebender Spieler
PlayerState makeSpawnState(const glm::vec3& pos, float yaw, const CombatParams& combat);

inline AABB playerBox(const PlayerState& s, const MoveParams& m) {
    return AABB::fromCenterHalf(s.pos + glm::vec3(0.0f, m.halfExtents.y, 0.0f), m.halfExtents);
}

}  // namespace arena
