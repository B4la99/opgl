#include "arena/sim/Bot.h"

#include <algorithm>
#include <cmath>

namespace arena {

float BotBrain::rand01() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return static_cast<float>(rng_ & 0xFFFFFF) / static_cast<float>(0x1000000);
}

InputCmd BotBrain::think(const PlayerState& self, const PlayerState* target, const StaticWorld& world,
                         const SimParams& params, uint32_t seq) {
    InputCmd cmd;
    cmd.seq = seq;
    cmd.yaw = self.yaw;

    if (!self.alive()) return cmd;

    const float dt = kDt;
    strafeTimer_ -= dt;
    jumpTimer_ -= dt;
    dashTimer_ -= dt;
    wanderTimer_ -= dt;

    // Festgefahren? (kaum Bewegung, obwohl wir laufen wollen)
    const float moved = glm::length(glm::vec2(self.pos.x - lastPos_.x, self.pos.z - lastPos_.z));
    lastPos_ = self.pos;
    stuckTimer_ = moved < 0.4f * kDt ? stuckTimer_ + dt : 0.0f;

    if (strafeTimer_ <= 0.0f) {
        strafeDir_ = rand01() < 0.5f ? -1.0f : 1.0f;
        strafeTimer_ = 0.6f + rand01() * 1.2f;
    }

    bool wantJump = false;
    bool wantDash = false;

    if (!target) {
        // Umherlaufen
        if (wanderTimer_ <= 0.0f) {
            wanderYaw_ = (rand01() - 0.5f) * 6.28f;
            wanderTimer_ = 1.5f + rand01() * 2.0f;
        }
        yaw_ = wanderYaw_;
        cmd.moveZ = 127;
    } else {
        const glm::vec3 chest = self.pos + glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 tChest = target->pos + glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 to = tChest - chest;
        const glm::vec2 flat(to.x, to.z);
        const float dist = glm::length(flat);

        // Zielen (mit etwas Streuung, sonst treffen Bots zu gut)
        const float noise = (rand01() - 0.5f) * 0.10f;
        yaw_ = std::atan2(to.x, -to.z) + noise;
        const glm::vec3 eye = self.pos + glm::vec3(0.0f, kEyeHeight, 0.0f);
        const glm::vec3 toEye = tChest - eye;
        const float horiz = std::max(glm::length(glm::vec2(toEye.x, toEye.z)), 0.01f);
        cmd.pitch = std::atan2(toEye.y, horiz) + (rand01() - 0.5f) * 0.05f;

        // Sichtlinie
        bool visible = true;
        {
            const glm::vec3 d = tChest - eye;
            const float len = glm::length(d);
            RayHit hit;
            if (len > 0.01f && world.raycast(eye, d / len, len, hit)) visible = false;
        }

        if (dist > 3.5f) cmd.moveZ = 127;
        if (dist < 2.2f) cmd.moveZ = -60;
        cmd.moveX = static_cast<int8_t>(strafeDir_ * (dist < 12.0f ? 100.0f : 40.0f));

        if (dist < params.combat.meleeRange + 0.4f && visible) cmd.buttons |= BtnMelee;
        if (dist >= 4.0f && dist < 40.0f && visible && rand01() < 0.55f) cmd.buttons |= BtnShoot;
        if (dashTimer_ <= 0.0f && dist > 5.0f) {
            wantDash = true;
            dashTimer_ = 2.0f + rand01() * 3.0f;
        }
    }

    if (jumpTimer_ <= 0.0f || stuckTimer_ > 0.5f) {
        wantJump = true;
        jumpTimer_ = 1.0f + rand01() * 2.5f;
        if (stuckTimer_ > 0.5f) {
            strafeDir_ = -strafeDir_;
            stuckTimer_ = 0.0f;
        }
    }

    cmd.yaw = yaw_;
    // Tasten-Flanken: ein Tick gedrueckt, ein Tick losgelassen (die Simulation erkennt nur Flanken)
    if (wantJump && !(self.prevButtons & BtnJump)) cmd.buttons |= BtnJump;
    if (wantDash && !(self.prevButtons & BtnDash)) cmd.buttons |= BtnDash;
    if ((cmd.buttons & BtnMelee) && (self.prevButtons & BtnMelee)) cmd.buttons &= static_cast<uint8_t>(~BtnMelee);
    return cmd;
}

}  // namespace arena
