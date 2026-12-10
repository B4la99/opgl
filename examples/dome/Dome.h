#pragma once
// Spiellogik "Dome": graben, Erz zur Kuppel tragen, Wellen abwehren. Kein OpenGL, kein Fenster -> testbar.
// Koordinaten: x nach rechts, y nach oben, Oberflaeche bei y = 0, Kuppel in der Mitte (x = 0).

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dome {

enum class Cell : uint8_t { Air, Dirt, Rock, Iron, Gold };
enum class Phase { Mine, Defend, Over };
enum class Up { Laser, Dome, Drill, Capacity };
enum class Ev { Dug, Collect, Deposit, Shot, Kill, DomeHit, WaveStart, WaveEnd, Bought };

struct Event {
    Ev kind;
    glm::vec2 pos;
};
struct Monster {
    glm::vec2 pos;
    float hp, speed;
    int side;  // -1 links, +1 rechts
    bool alive = true;
};

constexpr int kW = 41, kD = 26;
constexpr float kDomeR = 2.2f, kPlayerR = 0.3f, kShaft = 1.2f, kCeiling = 2.0f;

struct Game {
    Cell cells[kD][kW];
    glm::vec2 player{0.0f, 0.3f}, facing{0.0f, -1.0f};
    std::vector<Cell> carried;
    int iron = 0, gold = 0;
    int laserLevel = 0, domeLevel = 0, drillLevel = 0, capLevel = 0;
    float domeHp = 100.0f;
    Phase phase = Phase::Mine;
    float timer = 60.0f;
    int wave = 1;
    std::vector<Monster> monsters;
    int spawnLeft = 0;
    float spawnTimer = 0.0f, hitCd = 0.0f;
    bool laserOn = false, full = false;
    glm::vec2 laserDir{0.0f, 1.0f};
    std::vector<Event> events;  // vom Zeichen-/Audiocode abholen und leeren
    float digProgress = 0.0f;
    int digCx = -1, digRow = -1;
    unsigned rng = 12345u;

    Game(unsigned seed = 12345u) { reset(seed); }

    // ---- Werte ----
    float domeMax() const { return 100.0f + 40.0f * static_cast<float>(domeLevel); }
    float laserDps() const { return 35.0f + 20.0f * static_cast<float>(laserLevel); }
    float drillPower() const { return 1.0f + 0.5f * static_cast<float>(drillLevel); }
    int capacity() const { return 2 + capLevel; }
    glm::vec2 turret() const { return {0.0f, 1.6f}; }
    bool inDome() const { return player.y > -0.5f && std::fabs(player.x) < kShaft + 0.2f; }
    int cost(Up u) const {
        switch (u) {
            case Up::Laser: return 4 + 4 * laserLevel;
            case Up::Dome: return 5 + 5 * domeLevel;
            case Up::Drill: return 3 + 3 * drillLevel;
            default: return 1 + capLevel;  // Gold
        }
    }

    void reset(unsigned seed) {
        rng = seed ? seed : 1u;
        for (int r = 0; r < kD; ++r)
            for (int c = 0; c < kW; ++c) {
                Cell t = Cell::Dirt;
                const float f = rand01();
                if (r >= 1 && f < 0.08f) t = Cell::Iron;
                else if (r >= 5 && f < 0.20f) t = Cell::Rock;
                else if (r >= 10 && f > 0.96f) t = Cell::Gold;
                cells[r][c] = t;
            }
        for (int r = 0; r < 2; ++r)
            for (int c = kW / 2 - 1; c <= kW / 2 + 1; ++c) cells[r][c] = Cell::Air;
        cells[3][kW / 2 - 3] = Cell::Iron;
        cells[4][kW / 2 + 3] = Cell::Iron;
        cells[6][kW / 2] = Cell::Iron;
        cells[11][kW / 2 + 1] = Cell::Gold;
        player = {0.0f, 0.3f};
        carried.clear();
        iron = gold = 0;
        laserLevel = domeLevel = drillLevel = capLevel = 0;
        domeHp = domeMax();
        phase = Phase::Mine;
        timer = 60.0f;
        wave = 1;
        monsters.clear();
        spawnLeft = 0;
        laserOn = full = false;
        digCx = digRow = -1;
        digProgress = 0.0f;
        events.clear();
    }

    // ---- Welt ----
    static glm::vec2 cellCenter(int cx, int row) { return {static_cast<float>(cx - kW / 2), -static_cast<float>(row) - 0.5f}; }
    static bool toCell(const glm::vec2& p, int& cx, int& row) {
        cx = static_cast<int>(std::floor(p.x + kW * 0.5f));
        row = static_cast<int>(std::floor(-p.y));
        return cx >= 0 && cx < kW && row >= 0 && row < kD;
    }
    bool solidAt(const glm::vec2& p) const {
        if (p.y >= 0.0f) return false;
        int cx, row;
        if (!toCell(p, cx, row)) return true;  // Rand der Welt
        return cells[row][cx] != Cell::Air;
    }
    bool blocked(const glm::vec2& p) const {
        const float r = kPlayerR;
        if (p.y + r > 0.0f && (std::fabs(p.x) + r > kShaft || p.y + r > kCeiling)) return true;  // ausserhalb der Kuppel nicht ueber die Erde
        return solidAt({p.x - r, p.y - r}) || solidAt({p.x + r, p.y - r}) || solidAt({p.x - r, p.y + r}) || solidAt({p.x + r, p.y + r});
    }
    static float hardness(Cell c) {
        switch (c) {
            case Cell::Dirt: return 0.6f;
            case Cell::Rock: return 2.5f;
            case Cell::Iron: return 1.2f;
            case Cell::Gold: return 2.0f;
            default: return 0.0f;
        }
    }

    // ---- Spieler: laufen = graben ----
    void movePlayer(const glm::vec2& dir, float dt) {
        if (phase != Phase::Mine) return;
        full = false;
        if (dir.x == 0.0f && dir.y == 0.0f) return;
        const glm::vec2 n = glm::normalize(dir);
        facing = n;
        bool dug = false;
        for (int axis = 0; axis < 2; ++axis) {
            const float d = n[axis] * 5.0f * dt;
            if (d == 0.0f) continue;
            glm::vec2 np = player;
            np[axis] += d;
            if (!blocked(np)) {
                player = np;
                continue;
            }
            glm::vec2 probe = player;
            probe[axis] += (d > 0 ? 1.0f : -1.0f) * (kPlayerR + std::fabs(d) + 0.01f);
            if (!dug) dug = dig(probe, dt);
        }
        if (!dug) digCx = digRow = -1;
    }

    bool dig(const glm::vec2& at, float dt) {
        int cx, row;
        if (!toCell(at, cx, row) || cells[row][cx] == Cell::Air) return false;
        Cell& c = cells[row][cx];
        const bool ore = c == Cell::Iron || c == Cell::Gold;
        if (ore && static_cast<int>(carried.size()) >= capacity()) {
            full = true;
            return false;
        }
        if (cx != digCx || row != digRow) {
            digCx = cx;
            digRow = row;
            digProgress = 0.0f;
        }
        digProgress += drillPower() * dt;
        if (digProgress >= hardness(c)) {
            if (ore) {
                carried.push_back(c);
                events.push_back({Ev::Collect, cellCenter(cx, row)});
            }
            events.push_back({Ev::Dug, cellCenter(cx, row)});
            c = Cell::Air;
            digCx = digRow = -1;
            digProgress = 0.0f;
        }
        return true;
    }

    float digFraction() const { return digCx < 0 ? 0.0f : std::min(1.0f, digProgress / hardness(cells[digRow][digCx])); }

    bool buy(Up u) {
        if (phase != Phase::Mine || !inDome()) return false;
        int& stock = (u == Up::Capacity) ? gold : iron;
        if (stock < cost(u)) return false;
        stock -= cost(u);
        switch (u) {
            case Up::Laser: ++laserLevel; break;
            case Up::Dome: ++domeLevel; domeHp = std::min(domeMax(), domeHp + 40.0f); break;
            case Up::Drill: ++drillLevel; break;
            case Up::Capacity: ++capLevel; break;
        }
        events.push_back({Ev::Bought, player});
        return true;
    }

    // ---- Ablauf ----
    void update(float dt, const glm::vec2& aim, bool firing) {
        laserOn = false;
        if (phase == Phase::Over) return;
        if (phase == Phase::Mine) {
            if (inDome() && !carried.empty()) deposit();
            timer -= dt;
            if (timer <= 0.0f) startWave();
        } else {
            updateWave(dt, aim, firing);
        }
    }

    void deposit() {
        for (Cell c : carried) (c == Cell::Gold ? gold : iron) += 1;
        carried.clear();
        events.push_back({Ev::Deposit, player});
    }

    void startWave() {
        if (!carried.empty()) deposit();
        player = {0.0f, 0.3f};
        phase = Phase::Defend;
        spawnLeft = 5 + wave * 3;
        spawnTimer = 0.5f;
        events.push_back({Ev::WaveStart, player});
    }

    void updateWave(float dt, const glm::vec2& aim, bool firing) {
        spawnTimer -= dt;
        hitCd -= dt;
        if (spawnLeft > 0 && spawnTimer <= 0.0f) {
            const int side = (spawnLeft % 2) ? -1 : 1;
            Monster m;
            m.side = side;
            m.pos = {static_cast<float>(side) * (kW * 0.5f + 1.0f), 0.5f};
            m.hp = 40.0f + 12.0f * static_cast<float>(wave);
            m.speed = std::min(3.0f, 1.4f + 0.12f * static_cast<float>(wave));
            monsters.push_back(m);
            --spawnLeft;
            spawnTimer = 1.2f;
        }
        const glm::vec2 o = turret();
        glm::vec2 d = aim - o;
        if (glm::length(d) > 0.001f) laserDir = glm::normalize(d);
        if (firing) {
            if (!laserOn) events.push_back({Ev::Shot, o});
            laserOn = true;
        }
        for (Monster& m : monsters) {
            if (!m.alive) continue;
            if (std::fabs(m.pos.x) > kDomeR + 0.3f) {
                m.pos.x -= static_cast<float>(m.side) * m.speed * dt;
            } else {
                const float hit = 4.0f * dt;
                domeHp -= hit;
                if (hitCd <= 0.0f) {
                    events.push_back({Ev::DomeHit, m.pos});
                    hitCd = 0.4f;
                }
            }
            if (laserOn) {
                const glm::vec2 t = m.pos - o;
                const float along = glm::clamp(glm::dot(t, laserDir), 0.0f, 22.0f);
                if (glm::length(t - laserDir * along) < 0.6f) {
                    m.hp -= laserDps() * dt;
                    if (m.hp <= 0.0f) {
                        m.alive = false;
                        events.push_back({Ev::Kill, m.pos});
                    }
                }
            }
        }
        monsters.erase(std::remove_if(monsters.begin(), monsters.end(), [](const Monster& m) { return !m.alive; }), monsters.end());
        if (domeHp <= 0.0f) {
            domeHp = 0.0f;
            phase = Phase::Over;
            return;
        }
        if (spawnLeft == 0 && monsters.empty()) {
            ++wave;
            phase = Phase::Mine;
            timer = 60.0f;
            domeHp = std::min(domeMax(), domeHp + 20.0f);
            events.push_back({Ev::WaveEnd, player});
        }
    }

    float rand01() {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return static_cast<float>(rng & 0xFFFFFF) / 16777216.0f;
    }
};

}  // namespace dome
