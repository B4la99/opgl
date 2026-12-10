#pragma once

#include "arena/sim/ArenaMap.h"
#include "arena/sim/Bot.h"
#include "arena/sim/Sim.h"

#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace arena {

struct ShotEvent {
    uint8_t shooter = 0;
    glm::vec3 from{0.0f};
    glm::vec3 to{0.0f};
    int hit = -1;  // getroffener Spieler oder -1
};

// Die autoritative Spielwelt (Host oder Dedicated Server). Kennt kein Netzwerk:
// Eingaben kommen per pushInput(), Zustand wird per state() gelesen.
class Match {
public:
    Match(const ArenaMap& map, const SimParams& params);

    // Neuer Spieler, -1 wenn voll
    int addPlayer(const std::string& name, bool bot);
    void removePlayer(int id);
    bool has(int id) const { return id >= 0 && id < kMaxPlayers && slots_[static_cast<size_t>(id)].used; }
    std::vector<int> playerIds() const;
    int playerCount() const;

    void pushInput(int id, const InputCmd& cmd);
    uint32_t lastReceivedSeq(int id) const { return slots_[static_cast<size_t>(id)].lastReceived; }
    uint32_t lastProcessedSeq(int id) const { return slots_[static_cast<size_t>(id)].lastProcessed; }

    // Ein Spieltakt (1/60 s)
    void tick();
    uint32_t tickCount() const { return tick_; }

    const PlayerState& state(int id) const { return slots_[static_cast<size_t>(id)].state; }
    PlayerState& state(int id) { return slots_[static_cast<size_t>(id)].state; }
    const std::string& name(int id) const { return slots_[static_cast<size_t>(id)].name; }
    bool isBot(int id) const { return slots_[static_cast<size_t>(id)].bot; }

    // Schuesse seit dem letzten Aufruf (fuer Leuchtspuren)
    std::vector<ShotEvent> takeShots();

    const ArenaMap& map() const { return map_; }
    const SimParams& params() const { return params_; }

private:
    struct Slot {
        bool used = false;
        bool bot = false;
        std::string name;
        PlayerState state;
        std::deque<InputCmd> queue;
        InputCmd last;
        uint32_t lastReceived = 0;
        uint32_t lastProcessed = 0;
        uint32_t botSeq = 0;
        std::unique_ptr<BotBrain> brain;
    };

    void respawn(int id);
    glm::vec3 pickSpawn(int forPlayer, float& yawOut) const;
    void resolve(int id, const SimEvent& e);
    void applyDamage(int victim, int attacker, float amount);

    ArenaMap map_;
    SimParams params_;
    Slot slots_[kMaxPlayers];
    uint32_t tick_ = 0;
    uint32_t spawnCounter_ = 0;
    std::vector<ShotEvent> shots_;
};

}  // namespace arena
