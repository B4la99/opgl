#pragma once

#include "core/Bytes.h"
#include "physics/Collision.h"
#include "core/Config.h"

#include <glm/glm.hpp>

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// Gemeinsame Typen der Arena-Simulation. Diese Dateien kennen weder OpenGL noch SDL:
// derselbe Code laeuft auf dem Host, beim Client (Vorhersage), im Dedicated Server und in den Tests.

namespace arena {

constexpr int kTickRate = 60;
constexpr float kDt = 1.0f / static_cast<float>(kTickRate);
constexpr int kMaxPlayers = 16;
constexpr float kEyeHeight = 1.6f;

// Blickrichtung aus Yaw/Pitch (yaw 0 = Blick nach -z)
inline glm::vec3 forwardFromAngles(float yaw, float pitch) {
    return glm::vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch), -std::cos(pitch) * std::cos(yaw));
}
inline glm::vec3 flatForward(float yaw) { return glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw)); }
inline glm::vec3 flatRight(float yaw) { return glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw)); }

enum Button : uint8_t { BtnJump = 1, BtnDash = 2, BtnMelee = 4, BtnShoot = 8 };

struct InputCmd {
    uint32_t seq = 0;
    int8_t moveX = 0;  // -127..127, rechts positiv
    int8_t moveZ = 0;  // -127..127, vorwaerts positiv
    float yaw = 0.0f;
    float pitch = 0.0f;
    uint8_t buttons = 0;

    void write(ByteWriter& w) const {
        w.u32(seq);
        w.u8(static_cast<uint8_t>(moveX));
        w.u8(static_cast<uint8_t>(moveZ));
        w.f32(yaw);
        w.f32(pitch);
        w.u8(buttons);
    }
    // Pakete kommen aus dem Netz: NaN/Inf wuerden Position und Geschwindigkeit dauerhaft vergiften.
    bool valid() const { return std::isfinite(yaw) && std::isfinite(pitch); }
    static InputCmd read(ByteReader& r) {
        InputCmd c;
        c.seq = r.u32();
        c.moveX = static_cast<int8_t>(r.u8());
        c.moveZ = static_cast<int8_t>(r.u8());
        c.yaw = r.f32();
        c.pitch = r.f32();
        c.buttons = r.u8() & (BtnJump | BtnDash | BtnMelee | BtnShoot);  // unbekannte Bits ignorieren
        return c;
    }
};

enum class Motion : uint8_t { Ground = 0, Air = 1, WallRun = 2, Dash = 3, Dead = 4 };

struct PlayerState {
    glm::vec3 pos{0.0f};  // Fuesse
    glm::vec3 vel{0.0f};
    float yaw = 0.0f;
    float pitch = 0.0f;
    Motion motion = Motion::Air;

    // Bewegung
    glm::vec3 wallNormal{0.0f};
    float wallRunLeft = 0.0f;   // verbleibende Wandlauf-Zeit seit der letzten Landung
    float wallJumpLock = 0.0f;  // kurze Sperre nach einem Wandsprung
    float dashLeft = 0.0f;
    float dashCooldown = 0.0f;
    glm::vec3 dashDir{0.0f};
    uint8_t prevButtons = 0;

    // Kampf
    float health = 100.0f;
    uint8_t combo = 0;           // Index des letzten/aktuellen Schlags (0..2)
    float attackTime = 0.0f;     // Restdauer der Schlag-Animation
    float attackCooldown = 0.0f;
    float comboWindow = 0.0f;    // solange > 0, geht der naechste Schlag in die Kombo
    float meleeHitIn = -1.0f;    // Zeit bis der Treffer-Moment kommt (< 0: kein Schlag offen)
    float fireCooldown = 0.0f;

    // Match
    float respawnIn = 0.0f;
    uint16_t kills = 0;
    uint16_t deaths = 0;

    bool alive() const { return health > 0.0f; }

    // Alles (Besitzer): fuer Vorhersage und Abgleich
    void writeFull(ByteWriter& w) const;
    static PlayerState readFull(ByteReader& r);

    // Kompakt (andere Spieler): nur, was man zum Zeichnen braucht
    void writeView(ByteWriter& w) const;
    static PlayerState readView(ByteReader& r);
};

// Ereignisse, die ein Spieler-Schritt ausloest. Schaden entscheidet nur der Host.
struct SimEvent {
    enum class Type : uint8_t { MeleeHit, Shot };
    Type type = Type::Shot;
    glm::vec3 origin{0.0f};  // Brust (Nahkampf) bzw. Auge (Schuss)
    glm::vec3 dir{0.0f};
    uint8_t combo = 0;
};

// ---- Parameter (aus config/*.ini, Standardwerte im Code) -------------------------------------
struct MoveParams {
    glm::vec3 halfExtents{0.35f, 0.9f, 0.35f};
    float moveSpeed = 6.5f;
    float groundAccel = 60.0f;
    float groundDecel = 50.0f;
    float airAccel = 22.0f;
    float airMaxSpeed = 7.0f;
    float gravity = 22.0f;
    float jumpSpeed = 7.8f;

    float dashSpeed = 17.0f;
    float dashTime = 0.22f;
    float dashCooldown = 0.9f;

    float wallRunSpeed = 7.5f;
    float wallRunMax = 1.4f;
    float wallRunGravity = 2.5f;
    float wallRunStick = 2.0f;
    float wallRunMinInput = 0.3f;
    float wallJumpOut = 6.5f;
    float wallJumpUp = 8.0f;
    float wallJumpLock = 0.3f;
};

struct CombatParams {
    float maxHealth = 100.0f;
    float respawnTime = 3.0f;

    float meleeRange = 2.4f;
    float meleeArcCos = 0.45f;    // cos des halben Trefferwinkels
    float meleeHitDelay = 0.14f;
    float meleeDamage[3] = {14.0f, 14.0f, 26.0f};
    float meleeDuration[3] = {0.34f, 0.34f, 0.55f};
    float meleeComboWindow = 0.45f;
    float meleeKnockback = 6.0f;
    float meleeMoveFactor = 0.5f;  // Tempo waehrend des Schlags

    float gunDamage = 12.0f;
    float gunRate = 6.0f;
    float gunRange = 80.0f;
};

struct SimParams {
    MoveParams move;
    CombatParams combat;

    static SimParams fromConfig(const Config& movement, const Config& weapons);
};

}  // namespace arena
