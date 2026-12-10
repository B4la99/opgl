#include "core/Particles.h"

#include "core/Config.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

template <size_t N>
bool floats(const std::string& s, float (&out)[N]) {
    std::string fmt;
    for (size_t i = 0; i < N; ++i) fmt += i ? " , %f" : "%f";
    float v[4] = {0, 0, 0, 0};
    const int n = std::sscanf(s.c_str(), fmt.c_str(), &v[0], &v[1], &v[2], &v[3]);
    if (n < static_cast<int>(N)) return false;
    for (size_t i = 0; i < N; ++i) out[i] = v[i];
    return true;
}

}  // namespace

bool ParticleConfig::parse(const std::string& text, ParticleConfig& out, std::string& error) {
    Config cfg;
    cfg.parse(text);
    const Config::Section* s = cfg.find("particles");
    if (!s) {
        error = "Abschnitt [particles] fehlt";
        return false;
    }
    ParticleConfig c;
    c.name = out.name;
    c.texture = s->getString("texture", "");
    c.additive = s->getString("blend", "add") != "alpha";
    c.maxParticles = std::clamp(s->getInt("max", c.maxParticles), 1, 20000);
    c.rate = std::max(s->getFloat("rate", c.rate), 0.0f);
    c.spread = std::clamp(s->getFloat("spread", c.spread), 0.0f, 180.0f);
    c.radius = std::max(s->getFloat("radius", c.radius), 0.0f);
    c.drag = std::max(s->getFloat("drag", c.drag), 0.0f);
    float a2[2];
    if (floats(s->getString("lifetime", ""), a2)) c.lifetime = {std::max(a2[0], 0.05f), std::max(a2[1], a2[0])};
    if (floats(s->getString("speed", ""), a2)) c.speed = {a2[0], std::max(a2[1], a2[0])};
    if (floats(s->getString("size", ""), a2)) c.size = {a2[0], a2[1]};
    float a3[3];
    if (floats(s->getString("direction", ""), a3)) {
        const glm::vec3 d(a3[0], a3[1], a3[2]);
        if (glm::length(d) > 1e-4f) c.direction = glm::normalize(d);
    }
    if (floats(s->getString("gravity", ""), a3)) c.gravity = {a3[0], a3[1], a3[2]};
    float a4[4];
    if (floats(s->getString("color_start", ""), a4)) c.colorStart = {a4[0], a4[1], a4[2], a4[3]};
    if (floats(s->getString("color_end", ""), a4)) c.colorEnd = {a4[0], a4[1], a4[2], a4[3]};
    out = std::move(c);
    return true;
}

ParticleSystem::ParticleSystem(const ParticleConfig& config, unsigned seed) : config_(config), state_(seed ? seed : 1u) {}

float ParticleSystem::rand01() {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return static_cast<float>(state_ & 0xFFFFFF) / 16777216.0f;
}

void ParticleSystem::spawn() {
    if (static_cast<int>(particles_.size()) >= config_.maxParticles) return;
    const glm::vec3 dir = config_.direction;
    const glm::vec3 up = std::fabs(dir.y) > 0.99f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
    const glm::vec3 t = glm::normalize(glm::cross(up, dir));
    const glm::vec3 b = glm::cross(dir, t);

    const float angle = glm::radians(config_.spread) * std::sqrt(rand01());
    const float around = rand01() * 6.2831853f;
    const glm::vec3 d = dir * std::cos(angle) + (t * std::cos(around) + b * std::sin(around)) * std::sin(angle);

    Particle p;
    p.pos = position;
    if (config_.radius > 0.0f) {
        glm::vec3 r(rand01() * 2 - 1, rand01() * 2 - 1, rand01() * 2 - 1);
        if (glm::length(r) > 1.0f) r = glm::normalize(r);
        p.pos += r * config_.radius;
    }
    p.vel = d * (config_.speed.x + (config_.speed.y - config_.speed.x) * rand01());
    p.life = config_.lifetime.x + (config_.lifetime.y - config_.lifetime.x) * rand01();
    p.size0 = config_.size.x;
    p.size1 = config_.size.y;
    p.c0 = config_.colorStart;
    p.c1 = config_.colorEnd;
    particles_.push_back(p);
}

void ParticleSystem::burst(int count) {
    for (int i = 0; i < count; ++i) spawn();
}

void ParticleSystem::update(float dt) {
    if (emitting && config_.rate > 0.0f) {
        carry_ += config_.rate * dt;
        const int n = static_cast<int>(carry_);
        carry_ -= static_cast<float>(n);
        for (int i = 0; i < n; ++i) spawn();
    }
    const float damp = std::exp(-config_.drag * dt);
    for (Particle& p : particles_) {
        p.age += dt;
        p.vel += config_.gravity * dt;
        p.vel *= damp;
        p.pos += p.vel * dt;
    }
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(), [](const Particle& p) { return p.age >= p.life; }), particles_.end());
}
