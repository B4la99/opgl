#include "arena/sim/Types.h"

namespace arena {

void PlayerState::writeFull(ByteWriter& w) const {
    w.vec3(pos);
    w.vec3(vel);
    w.f32(yaw);
    w.f32(pitch);
    w.u8(static_cast<uint8_t>(motion));
    w.vec3(wallNormal);
    w.f32(wallRunLeft);
    w.f32(wallJumpLock);
    w.f32(dashLeft);
    w.f32(dashCooldown);
    w.vec3(dashDir);
    w.u8(prevButtons);
    w.f32(health);
    w.u8(combo);
    w.f32(attackTime);
    w.f32(attackCooldown);
    w.f32(comboWindow);
    w.f32(meleeHitIn);
    w.f32(fireCooldown);
    w.f32(respawnIn);
    w.u16(kills);
    w.u16(deaths);
}

PlayerState PlayerState::readFull(ByteReader& r) {
    PlayerState s;
    s.pos = r.vec3();
    s.vel = r.vec3();
    s.yaw = r.f32();
    s.pitch = r.f32();
    s.motion = static_cast<Motion>(r.u8());
    s.wallNormal = r.vec3();
    s.wallRunLeft = r.f32();
    s.wallJumpLock = r.f32();
    s.dashLeft = r.f32();
    s.dashCooldown = r.f32();
    s.dashDir = r.vec3();
    s.prevButtons = r.u8();
    s.health = r.f32();
    s.combo = r.u8();
    s.attackTime = r.f32();
    s.attackCooldown = r.f32();
    s.comboWindow = r.f32();
    s.meleeHitIn = r.f32();
    s.fireCooldown = r.f32();
    s.respawnIn = r.f32();
    s.kills = r.u16();
    s.deaths = r.u16();
    return s;
}

void PlayerState::writeView(ByteWriter& w) const {
    w.vec3(pos);
    w.vec3(vel);
    w.f32(yaw);
    w.f32(pitch);
    w.u8(static_cast<uint8_t>(motion));
    w.f32(health);
    w.u8(combo);
    w.f32(attackTime);
    w.f32(respawnIn);
    w.u16(kills);
    w.u16(deaths);
}

PlayerState PlayerState::readView(ByteReader& r) {
    PlayerState s;
    s.pos = r.vec3();
    s.vel = r.vec3();
    s.yaw = r.f32();
    s.pitch = r.f32();
    s.motion = static_cast<Motion>(r.u8());
    s.health = r.f32();
    s.combo = r.u8();
    s.attackTime = r.f32();
    s.respawnIn = r.f32();
    s.kills = r.u16();
    s.deaths = r.u16();
    return s;
}

SimParams SimParams::fromConfig(const Config& m, const Config& w) {
    SimParams p;
    MoveParams& mv = p.move;
    mv.halfExtents = m.getVec3("body", "half_extents", mv.halfExtents);
    mv.moveSpeed = m.getFloat("ground", "speed", mv.moveSpeed);
    mv.groundAccel = m.getFloat("ground", "accel", mv.groundAccel);
    mv.groundDecel = m.getFloat("ground", "decel", mv.groundDecel);
    mv.airAccel = m.getFloat("air", "accel", mv.airAccel);
    mv.airMaxSpeed = m.getFloat("air", "max_speed", mv.airMaxSpeed);
    mv.gravity = m.getFloat("air", "gravity", mv.gravity);
    mv.jumpSpeed = m.getFloat("air", "jump_speed", mv.jumpSpeed);
    mv.dashSpeed = m.getFloat("dash", "speed", mv.dashSpeed);
    mv.dashTime = m.getFloat("dash", "time", mv.dashTime);
    mv.dashCooldown = m.getFloat("dash", "cooldown", mv.dashCooldown);
    mv.wallRunSpeed = m.getFloat("wallrun", "speed", mv.wallRunSpeed);
    mv.wallRunMax = m.getFloat("wallrun", "max_time", mv.wallRunMax);
    mv.wallRunGravity = m.getFloat("wallrun", "gravity", mv.wallRunGravity);
    mv.wallRunStick = m.getFloat("wallrun", "stick", mv.wallRunStick);
    mv.wallRunMinInput = m.getFloat("wallrun", "min_input", mv.wallRunMinInput);
    mv.wallJumpOut = m.getFloat("walljump", "out_speed", mv.wallJumpOut);
    mv.wallJumpUp = m.getFloat("walljump", "up_speed", mv.wallJumpUp);
    mv.wallJumpLock = m.getFloat("walljump", "lock", mv.wallJumpLock);

    CombatParams& c = p.combat;
    c.maxHealth = w.getFloat("player", "health", c.maxHealth);
    c.respawnTime = w.getFloat("player", "respawn_time", c.respawnTime);
    c.meleeRange = w.getFloat("melee", "range", c.meleeRange);
    c.meleeArcCos = w.getFloat("melee", "arc_cos", c.meleeArcCos);
    c.meleeHitDelay = w.getFloat("melee", "hit_delay", c.meleeHitDelay);
    c.meleeComboWindow = w.getFloat("melee", "combo_window", c.meleeComboWindow);
    c.meleeKnockback = w.getFloat("melee", "knockback", c.meleeKnockback);
    c.meleeMoveFactor = w.getFloat("melee", "move_factor", c.meleeMoveFactor);
    for (int i = 0; i < 3; ++i) {
        const std::string n = std::to_string(i + 1);
        c.meleeDamage[i] = w.getFloat("melee", "damage" + n, c.meleeDamage[i]);
        c.meleeDuration[i] = w.getFloat("melee", "duration" + n, c.meleeDuration[i]);
    }
    c.gunDamage = w.getFloat("gun", "damage", c.gunDamage);
    c.gunRate = w.getFloat("gun", "rate", c.gunRate);
    c.gunRange = w.getFloat("gun", "range", c.gunRange);
    return p;
}

}  // namespace arena
