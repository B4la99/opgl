#include "arena/sim/Match.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace arena {

namespace {
constexpr size_t kMaxQueue = 12;
}

Match::Match(const ArenaMap& map, const SimParams& params) : map_(map), params_(params) {}

int Match::addPlayer(const std::string& name, bool bot) {
    for (int i = 0; i < kMaxPlayers; ++i) {
        Slot& s = slots_[i];
        if (s.used) continue;
        s = Slot{};
        s.used = true;
        s.bot = bot;
        s.name = name;
        if (bot) s.brain = std::make_unique<BotBrain>(static_cast<uint32_t>(i) + tick_ + 1);
        respawn(i);
        return i;
    }
    return -1;
}

void Match::removePlayer(int id) {
    if (!has(id)) return;
    slots_[static_cast<size_t>(id)] = Slot{};
}

std::vector<int> Match::playerIds() const {
    std::vector<int> ids;
    for (int i = 0; i < kMaxPlayers; ++i)
        if (slots_[i].used) ids.push_back(i);
    return ids;
}

int Match::playerCount() const {
    int n = 0;
    for (const Slot& s : slots_) n += s.used ? 1 : 0;
    return n;
}

void Match::pushInput(int id, const InputCmd& cmd) {
    if (!has(id) || !cmd.valid()) return;  // nicht endliche Winkel (NaN/Inf) verwerfen
    Slot& s = slots_[static_cast<size_t>(id)];
    // Nur neuere Eingaben annehmen (Pakete koennen doppelt oder vertauscht ankommen)
    if (s.lastReceived != 0 && static_cast<int32_t>(cmd.seq - s.lastReceived) <= 0) return;
    s.lastReceived = cmd.seq;
    s.queue.push_back(cmd);
    // Client laeuft zu schnell oder hat sich aufgestaut: aelteste verwerfen
    while (s.queue.size() > kMaxQueue) s.queue.pop_front();
}

glm::vec3 Match::pickSpawn(int forPlayer, float& yawOut) const {
    // Spawn, dessen naechster lebender Gegner am weitesten weg ist
    size_t best = spawnCounter_ % map_.spawns.size();
    float bestScore = -1.0f;
    for (size_t i = 0; i < map_.spawns.size(); ++i) {
        float nearest = 1e9f;
        for (int p = 0; p < kMaxPlayers; ++p) {
            if (p == forPlayer || !slots_[p].used || !slots_[p].state.alive()) continue;
            nearest = std::min(nearest, glm::length(slots_[p].state.pos - map_.spawns[i]));
        }
        // kleine Abwechslung, damit nicht immer derselbe Spawn gewinnt
        const float score = nearest + static_cast<float>((i + spawnCounter_) % 3) * 0.5f;
        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }
    yawOut = map_.spawnYaw[best];
    return map_.spawns[best];
}

void Match::respawn(int id) {
    float yaw = 0.0f;
    const glm::vec3 pos = pickSpawn(id, yaw);
    ++spawnCounter_;
    Slot& s = slots_[static_cast<size_t>(id)];
    const uint16_t kills = s.state.kills;
    const uint16_t deaths = s.state.deaths;
    s.state = makeSpawnState(pos, yaw, params_.combat);
    s.state.kills = kills;
    s.state.deaths = deaths;
}

void Match::applyDamage(int victim, int attacker, float amount) {
    Slot& v = slots_[static_cast<size_t>(victim)];
    if (!v.state.alive()) return;
    v.state.health -= amount;
    if (v.state.health <= 0.0f) {
        v.state.health = 0.0f;
        v.state.motion = Motion::Dead;
        v.state.respawnIn = params_.combat.respawnTime;
        v.state.vel = glm::vec3(0.0f);
        v.state.meleeHitIn = -1.0f;
        v.state.deaths += 1;
        if (attacker >= 0 && attacker != victim) slots_[static_cast<size_t>(attacker)].state.kills += 1;
    }
}

void Match::resolve(int id, const SimEvent& e) {
    const MoveParams& mp = params_.move;
    const CombatParams& cp = params_.combat;

    if (e.type == SimEvent::Type::MeleeHit) {
        const float dmg = cp.meleeDamage[std::min<int>(e.combo, 2)];
        for (int t = 0; t < kMaxPlayers; ++t) {
            if (t == id || !slots_[t].used || !slots_[t].state.alive()) continue;
            PlayerState& target = slots_[t].state;
            const glm::vec3 tc = target.pos + glm::vec3(0.0f, mp.halfExtents.y, 0.0f);
            const glm::vec3 d = tc - e.origin;
            const glm::vec2 flat(d.x, d.z);
            const float dist = glm::length(flat);
            if (dist > cp.meleeRange + mp.halfExtents.x || std::fabs(d.y) > 1.3f) continue;
            if (dist > 0.05f) {
                const float c = glm::dot(flat / dist, glm::vec2(e.dir.x, e.dir.z));
                if (c < cp.meleeArcCos) continue;
            }
            // Wand dazwischen?
            const float len = glm::length(d);
            RayHit hit;
            if (len > 0.01f && map_.world.raycast(e.origin, d / len, len, hit)) continue;

            applyDamage(t, id, dmg);
            if (target.alive()) {
                const glm::vec3 push = glm::normalize(glm::vec3(e.dir.x, 0.0f, e.dir.z)) * cp.meleeKnockback;
                target.vel.x += push.x;
                target.vel.z += push.z;
                target.vel.y = std::max(target.vel.y, 3.0f);
                if (target.motion == Motion::Ground || target.motion == Motion::WallRun) target.motion = Motion::Air;
            }
        }
        return;
    }

    // Schuss
    float best = cp.gunRange;
    int hitPlayer = -1;
    RayHit wall;
    if (map_.world.raycast(e.origin, e.dir, best, wall)) best = wall.t;
    for (int t = 0; t < kMaxPlayers; ++t) {
        if (t == id || !slots_[t].used || !slots_[t].state.alive()) continue;
        float tHit = 0.0f;
        if (rayAABB(e.origin, e.dir, playerBox(slots_[t].state, mp), best, tHit) && tHit <= best) {
            best = tHit;
            hitPlayer = t;
        }
    }
    ShotEvent shot;
    shot.shooter = static_cast<uint8_t>(id);
    shot.from = e.origin;
    shot.to = e.origin + e.dir * best;
    shot.hit = hitPlayer;
    shots_.push_back(shot);
    if (hitPlayer >= 0) applyDamage(hitPlayer, id, cp.gunDamage);
}

void Match::tick() {
    ++tick_;
    std::vector<std::pair<int, SimEvent>> events;
    std::vector<SimEvent> local;

    for (int id = 0; id < kMaxPlayers; ++id) {
        Slot& s = slots_[id];
        if (!s.used) continue;

        // Tot: nur auf Wiedereinstieg warten
        if (!s.state.alive()) {
            s.state.respawnIn -= kDt;
            if (s.state.respawnIn <= 0.0f) respawn(id);
            if (!s.queue.empty()) {
                s.lastProcessed = s.queue.back().seq;
                s.queue.clear();
            }
            continue;
        }

        // Eingabe bestimmen
        InputCmd cmd;
        if (s.bot) {
            const PlayerState* target = nullptr;
            float best = 1e9f;
            for (int o = 0; o < kMaxPlayers; ++o) {
                if (o == id || !slots_[o].used || !slots_[o].state.alive()) continue;
                const float d = glm::length(slots_[o].state.pos - s.state.pos);
                if (d < best) {
                    best = d;
                    target = &slots_[o].state;
                }
            }
            cmd = s.brain->think(s.state, target, map_.world, params_, ++s.botSeq);
            s.lastProcessed = cmd.seq;
        } else if (!s.queue.empty()) {
            cmd = s.queue.front();
            s.queue.pop_front();
            s.last = cmd;
            s.lastProcessed = cmd.seq;
        } else {
            // Keine neue Eingabe angekommen: letzte Bewegung weiterfuehren, Tasten-Flanken nicht wiederholen
            cmd = s.last;
        }

        local.clear();
        stepPlayer(s.state, cmd, map_.world, params_, &local);
        for (const SimEvent& e : local) events.emplace_back(id, e);

        // In den Abgrund gefallen
        if (s.state.pos.y < -40.0f) applyDamage(id, -1, 1e9f);
    }

    for (const auto& pe : events) resolve(pe.first, pe.second);
}

std::vector<ShotEvent> Match::takeShots() {
    std::vector<ShotEvent> out;
    out.swap(shots_);
    return out;
}

}  // namespace arena
