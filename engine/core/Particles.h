#pragma once
// Partikel: Konfiguration aus Datei (particles/<name>.part) und CPU-Simulation. Kein OpenGL:
// gezeichnet wird mit Renderer::drawParticles(system).
//
//   [particles]
//   texture = spark          ; textures/spark.png (leer = weicher Kreis)
//   blend = add              ; add | alpha
//   max = 300
//   rate = 60                ; pro Sekunde, 0 = nur burst()
//   lifetime = 0.8, 1.4      ; min, max in Sekunden
//   speed = 2, 4             ; min, max
//   direction = 0, 1, 0
//   spread = 25              ; Kegel-Halbwinkel in Grad
//   radius = 0.1             ; Spawn-Kugel
//   gravity = 0, -2, 0       ; negativ = faellt
//   drag = 0.5               ; Luftwiderstand 1/s
//   size = 0.3, 0.0          ; Start, Ende
//   color_start = 1, 0.6, 0.2, 1   ; sRGB + Alpha
//   color_end = 1, 0.1, 0, 0

#include <glm/glm.hpp>

#include <string>
#include <vector>

struct ParticleConfig {
    std::string name;
    std::string texture;
    bool additive = true;
    int maxParticles = 300;
    float rate = 50.0f;
    glm::vec2 lifetime{0.8f, 1.4f};
    glm::vec2 speed{2.0f, 4.0f};
    glm::vec3 direction{0.0f, 1.0f, 0.0f};
    float spread = 25.0f;
    float radius = 0.0f;
    glm::vec3 gravity{0.0f, -2.0f, 0.0f};
    float drag = 0.0f;
    glm::vec2 size{0.3f, 0.0f};
    glm::vec4 colorStart{1.0f, 0.6f, 0.2f, 1.0f};
    glm::vec4 colorEnd{1.0f, 0.1f, 0.0f, 0.0f};

    static bool parse(const std::string& text, ParticleConfig& out, std::string& error);
};

struct Particle {
    glm::vec3 pos{0.0f}, vel{0.0f};
    float age = 0.0f, life = 1.0f;
    float size0 = 0.3f, size1 = 0.0f;
    glm::vec4 c0{1.0f}, c1{1.0f};
};

class ParticleSystem {
public:
    explicit ParticleSystem(const ParticleConfig& config, unsigned seed = 1);

    glm::vec3 position{0.0f};
    bool emitting = true;   // false: keine neuen, vorhandene laufen aus

    void burst(int count);  // sofort so viele ausstossen
    void update(float dt);
    void clear() { particles_.clear(); }

    const std::vector<Particle>& particles() const { return particles_; }
    const ParticleConfig& config() const { return config_; }
    bool finished() const { return !emitting && particles_.empty(); }

private:
    float rand01();
    void spawn();

    ParticleConfig config_;
    std::vector<Particle> particles_;
    float carry_ = 0.0f;
    unsigned state_;
};
