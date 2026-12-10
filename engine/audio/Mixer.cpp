#include "audio/Mixer.h"

#include <algorithm>
#include <cmath>

int Mixer::play(std::shared_ptr<const SoundData> sound, const VoiceParams& params) {
    if (!sound || sound->frames() == 0) return 0;
    if (voices_.size() >= 64) voices_.erase(voices_.begin());  // aeltesten ersetzen
    Voice v;
    v.handle = nextHandle_++;
    v.sound = std::move(sound);
    v.p = params;
    spatialGains(v, v.gainL, v.gainR);
    voices_.push_back(std::move(v));
    return voices_.back().handle;
}

void Mixer::stop(int handle) {
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [&](const Voice& v) { return v.handle == handle; }), voices_.end());
}

void Mixer::stopBus(int bus) {
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [&](const Voice& v) { return v.p.bus == bus; }), voices_.end());
}

bool Mixer::playing(int handle) const {
    return std::any_of(voices_.begin(), voices_.end(), [&](const Voice& v) { return v.handle == handle; });
}

void Mixer::setListener(const glm::vec3& pos, const glm::vec3& forward, const glm::vec3& up) {
    listenerPos_ = pos;
    glm::vec3 r = glm::cross(forward, up);
    listenerRight_ = glm::length(r) > 1e-4f ? glm::normalize(r) : glm::vec3(1, 0, 0);
}

void Mixer::setPosition(int handle, const glm::vec3& pos) {
    for (Voice& v : voices_)
        if (v.handle == handle) v.p.position = pos;
}

void Mixer::spatialGains(const Voice& v, float& l, float& r) const {
    const int bus = std::clamp(v.p.bus, 0, kBuses - 1);
    float g = v.p.volume * busVolume[bus] * master;
    l = r = g;
    if (!v.p.spatial) return;
    const glm::vec3 d = v.p.position - listenerPos_;
    const float dist = glm::length(d);
    float atten = 1.0f;
    if (dist > v.p.refDistance) {
        const float t = std::clamp((dist - v.p.refDistance) / std::max(v.p.maxDistance - v.p.refDistance, 0.01f), 0.0f, 1.0f);
        atten = (1.0f - t) * (1.0f - t) * (v.p.refDistance / dist);  // Abfall mit der Entfernung, am Ende weich auf 0
    }
    const float pan = dist > 0.01f ? std::clamp(glm::dot(d / dist, listenerRight_), -1.0f, 1.0f) : 0.0f;
    const float angle = (pan * 0.5f + 0.5f) * 1.5707963f;  // gleichbleibende Gesamtlautstaerke
    l = g * atten * std::cos(angle) * 1.41421356f;
    r = g * atten * std::sin(angle) * 1.41421356f;
}

void Mixer::render(float* out, int frames) {
    std::fill(out, out + static_cast<size_t>(frames) * 2, 0.0f);
    for (Voice& v : voices_) {
        float tl, tr;
        spatialGains(v, tl, tr);
        const float step = static_cast<float>(1.0 / std::max(frames, 1));
        const double len = static_cast<double>(v.sound->frames());
        const float* s = v.sound->samples.data();
        for (int i = 0; i < frames; ++i) {
            if (v.pos >= len) {
                if (!v.p.loop) break;
                v.pos = std::fmod(v.pos, len);
            }
            const size_t i0 = static_cast<size_t>(v.pos);
            const size_t i1 = (i0 + 1 < v.sound->frames()) ? i0 + 1 : (v.p.loop ? 0 : i0);
            const float f = static_cast<float>(v.pos - static_cast<double>(i0));
            const float l = s[i0 * 2] * (1.0f - f) + s[i1 * 2] * f;
            const float r = s[i0 * 2 + 1] * (1.0f - f) + s[i1 * 2 + 1] * f;
            const float t = step * static_cast<float>(i);  // Lautstaerke ueber den Block weich ueberblenden
            out[i * 2] += l * (v.gainL + (tl - v.gainL) * t);
            out[i * 2 + 1] += r * (v.gainR + (tr - v.gainR) * t);
            v.pos += static_cast<double>(v.p.pitch);
        }
        v.gainL = tl;
        v.gainR = tr;
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(),
                                 [](const Voice& v) { return !v.p.loop && v.pos >= static_cast<double>(v.sound->frames()); }),
                  voices_.end());
    for (int i = 0; i < frames * 2; ++i) out[i] = std::clamp(out[i], -1.0f, 1.0f);
}
