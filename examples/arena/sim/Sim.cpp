#include "arena/sim/Sim.h"

#include <algorithm>
#include <cmath>

namespace arena {

namespace {

glm::vec2 moveToward(const glm::vec2& current, const glm::vec2& target, float maxDelta) {
    const glm::vec2 d = target - current;
    const float len = glm::length(d);
    if (len <= maxDelta || len < 1e-6f) return target;
    return current + d / len * maxDelta;
}

void tickDown(float& v, float dt) {
    if (v > 0.0f) v = std::max(0.0f, v - dt);
}

}  // namespace

PlayerState makeSpawnState(const glm::vec3& pos, float yaw, const CombatParams& combat) {
    PlayerState s;
    s.pos = pos;
    s.yaw = yaw;
    s.motion = Motion::Air;
    s.health = combat.maxHealth;
    return s;
}

void stepPlayer(PlayerState& s, const InputCmd& in, const StaticWorld& world, const SimParams& params,
                std::vector<SimEvent>* events) {
    const MoveParams& mp = params.move;
    const CombatParams& cp = params.combat;
    const float dt = kDt;

    const uint8_t pressed = static_cast<uint8_t>(in.buttons & ~s.prevButtons);
    s.prevButtons = in.buttons;

    s.yaw = in.yaw;
    s.pitch = std::clamp(in.pitch, -1.5f, 1.5f);

    if (!s.alive()) {
        s.motion = Motion::Dead;
        s.vel = glm::vec3(0.0f);
        return;
    }
    if (s.motion == Motion::Dead) s.motion = Motion::Air;

    tickDown(s.dashCooldown, dt);
    tickDown(s.wallJumpLock, dt);
    tickDown(s.attackTime, dt);
    tickDown(s.attackCooldown, dt);
    tickDown(s.comboWindow, dt);
    tickDown(s.fireCooldown, dt);

    // ---- Wunschrichtung
    const glm::vec3 fwd = flatForward(s.yaw);
    const glm::vec3 right = flatRight(s.yaw);
    glm::vec2 wish(0.0f);
    {
        const float mx = static_cast<float>(in.moveX) / 127.0f;
        const float mz = static_cast<float>(in.moveZ) / 127.0f;
        const glm::vec3 w = right * mx + fwd * mz;
        wish = glm::vec2(w.x, w.z);
        const float len = glm::length(wish);
        if (len > 1.0f) wish /= len;
    }
    const float wishLen = glm::length(wish);

    // ---- Dash (bricht Schlaege ab, wie ein Slash-Cancel)
    if ((pressed & BtnDash) && s.dashCooldown <= 0.0f && s.dashLeft <= 0.0f) {
        glm::vec2 d = wishLen > 0.1f ? wish / wishLen : glm::vec2(fwd.x, fwd.z);
        s.dashDir = glm::vec3(d.x, 0.0f, d.y);
        s.dashLeft = mp.dashTime;
        s.dashCooldown = mp.dashCooldown;
        s.motion = Motion::Dash;
        s.attackTime = 0.0f;
        s.attackCooldown = 0.0f;
        s.meleeHitIn = -1.0f;
        s.comboWindow = 0.0f;
    }

    // ---- Bewegungszustand
    glm::vec2 hv(s.vel.x, s.vel.z);

    if (s.motion == Motion::Dash) {
        hv = glm::vec2(s.dashDir.x, s.dashDir.z) * mp.dashSpeed;
        s.vel.y = 0.0f;
        s.dashLeft -= dt;
        if (s.dashLeft <= 0.0f) {
            s.dashLeft = 0.0f;
            hv *= 0.45f;  // nach dem Dash nicht mit voller Geschwindigkeit weiter
            s.motion = Motion::Air;
        }
    } else if (s.motion == Motion::WallRun) {
        glm::vec3 t = glm::cross(s.wallNormal, glm::vec3(0.0f, 1.0f, 0.0f));
        if (glm::dot(t, fwd) < 0.0f) t = -t;
        t = glm::length(t) > 1e-5f ? glm::normalize(t) : fwd;

        if (pressed & BtnJump) {
            // Wandsprung: weg von der Wand und nach oben
            const glm::vec3 v = s.wallNormal * mp.wallJumpOut + t * (mp.wallRunSpeed * 0.6f);
            hv = glm::vec2(v.x, v.z);
            s.vel.y = mp.wallJumpUp;
            s.wallJumpLock = mp.wallJumpLock;
            s.motion = Motion::Air;
        } else {
            const glm::vec3 v = t * mp.wallRunSpeed - s.wallNormal * mp.wallRunStick;
            hv = glm::vec2(v.x, v.z);
            s.vel.y = std::max(s.vel.y - mp.wallRunGravity * dt, -2.5f);
            s.wallRunLeft -= dt;
            if (s.wallRunLeft <= 0.0f) s.motion = Motion::Air;
        }
    } else if (s.motion == Motion::Ground) {
        float target = mp.moveSpeed;
        if (s.attackTime > 0.0f) target *= cp.meleeMoveFactor;
        const glm::vec2 goal = wish * target;
        hv = moveToward(hv, goal, (wishLen > 0.01f ? mp.groundAccel : mp.groundDecel) * dt);
        if (pressed & BtnJump) {
            s.vel.y = mp.jumpSpeed;
            s.motion = Motion::Air;
        } else {
            s.vel.y -= mp.gravity * dt;  // haelt den Bodenkontakt fuer die Kollisionserkennung
        }
    } else {  // Air
        if (wishLen > 0.01f) {
            const glm::vec2 dir = wish / wishLen;
            const float current = glm::dot(hv, dir);
            const float add = std::clamp(mp.airMaxSpeed * wishLen - current, 0.0f, mp.airAccel * dt);
            hv += dir * add;
        }
        s.vel.y -= mp.gravity * dt;
    }

    s.vel.x = hv.x;
    s.vel.z = hv.y;
    if (s.vel.y < -50.0f) s.vel.y = -50.0f;

    // ---- Bewegen und Kollision
    glm::vec3 center = s.pos + glm::vec3(0.0f, mp.halfExtents.y, 0.0f);
    const MoveResult r = world.move(center, mp.halfExtents, s.vel * dt);
    s.pos = center - glm::vec3(0.0f, mp.halfExtents.y, 0.0f);

    if (r.hitX) s.vel.x = 0.0f;
    if (r.hitZ) s.vel.z = 0.0f;
    if (r.hitCeiling && s.vel.y > 0.0f) s.vel.y = 0.0f;

    if (r.landed && s.vel.y <= 0.0f) {
        s.vel.y = 0.0f;
        if (s.motion != Motion::Dash) s.motion = Motion::Ground;
        s.wallRunLeft = mp.wallRunMax;
        s.wallNormal = glm::vec3(0.0f);
    } else if (s.motion == Motion::Ground) {
        s.motion = Motion::Air;  // Kante verlassen
    }

    // ---- Wandlauf beginnen / beenden
    if (s.motion == Motion::WallRun) {
        if (!r.hitWall())
            s.motion = Motion::Air;
        else
            s.wallNormal = r.wallNormal;
    } else if (s.motion == Motion::Air && r.hitWall() && s.wallJumpLock <= 0.0f && s.wallRunLeft > 0.0f &&
               wishLen > 0.01f) {
        const glm::vec3 n = r.wallNormal;
        const float into = -(wish.x * n.x + wish.y * n.z) / wishLen;
        if (into > mp.wallRunMinInput) {
            s.motion = Motion::WallRun;
            s.wallNormal = n;
            s.vel.y = std::max(s.vel.y, 1.5f);  // kleiner Schwung nach oben beim Anlaufen
        }
    }

    // ---- Nahkampf
    if (s.meleeHitIn > 0.0f) {
        s.meleeHitIn -= dt;
        if (s.meleeHitIn <= 0.0f) {
            s.meleeHitIn = -1.0f;
            if (events) {
                SimEvent e;
                e.type = SimEvent::Type::MeleeHit;
                e.origin = s.pos + glm::vec3(0.0f, mp.halfExtents.y, 0.0f);
                e.dir = flatForward(s.yaw);
                e.combo = s.combo;
                events->push_back(e);
            }
        }
    }
    if ((pressed & BtnMelee) && s.attackCooldown <= 0.0f && s.motion != Motion::Dash) {
        s.combo = s.comboWindow > 0.0f ? static_cast<uint8_t>((s.combo + 1) % 3) : 0;
        const float dur = cp.meleeDuration[s.combo];
        s.attackTime = dur;
        s.attackCooldown = dur * 0.85f;
        s.comboWindow = dur + cp.meleeComboWindow;
        s.meleeHitIn = cp.meleeHitDelay;
    }

    // ---- Schuss (gedrueckt halten = Dauerfeuer)
    if ((in.buttons & BtnShoot) && s.fireCooldown <= 0.0f) {
        s.fireCooldown = 1.0f / std::max(cp.gunRate, 0.1f);
        if (events) {
            SimEvent e;
            e.type = SimEvent::Type::Shot;
            e.origin = s.pos + glm::vec3(0.0f, kEyeHeight, 0.0f);
            e.dir = forwardFromAngles(s.yaw, s.pitch);
            events->push_back(e);
        }
    }
}

}  // namespace arena
