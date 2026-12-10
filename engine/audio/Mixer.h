#pragma once
// Mischt Stimmen zu Stereo-Float. Reine CPU, kein SDL: laeuft auch in Tests. Nicht thread-sicher
// (Audio sperrt von aussen).

#include <glm/glm.hpp>

#include <memory>
#include <vector>

struct SoundData {
    std::vector<float> samples;  // Stereo, verschachtelt (L, R, L, R ...), bei Mixer::kRate
    size_t frames() const { return samples.size() / 2; }
};

struct VoiceParams {
    float volume = 1.0f;
    float pitch = 1.0f;
    bool loop = false;
    bool spatial = false;
    glm::vec3 position{0.0f};
    float refDistance = 2.0f;   // bis hierhin volle Lautstaerke
    float maxDistance = 40.0f;  // ab hier still
    int bus = 0;                // 0 = sfx, 1 = music
};

class Mixer {
public:
    static constexpr int kRate = 48000;
    static constexpr int kBuses = 2;

    int play(std::shared_ptr<const SoundData> sound, const VoiceParams& params);  // Handle > 0
    void stop(int handle);
    void stopBus(int bus);
    void stopAll() { voices_.clear(); }
    bool playing(int handle) const;
    int voiceCount() const { return static_cast<int>(voices_.size()); }

    void setListener(const glm::vec3& pos, const glm::vec3& forward, const glm::vec3& up);
    void setPosition(int handle, const glm::vec3& pos);
    float master = 1.0f;
    float busVolume[kBuses] = {1.0f, 1.0f};

    // Schreibt `frames` Stereo-Frames (ueberschreibt).
    void render(float* out, int frames);

private:
    struct Voice {
        int handle = 0;
        std::shared_ptr<const SoundData> sound;
        VoiceParams p;
        double pos = 0.0;  // in Frames
        float gainL = 1.0f, gainR = 1.0f;  // geglaettet gegen Knacken
    };
    void spatialGains(const Voice& v, float& l, float& r) const;

    std::vector<Voice> voices_;
    int nextHandle_ = 1;
    glm::vec3 listenerPos_{0.0f}, listenerRight_{1.0f, 0.0f, 0.0f};
};
