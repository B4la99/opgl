#include "app/SceneFile.h"

#include "core/Log.h"

#include "resources/Shapes.h"

#include <glm/gtc/constants.hpp>

#include <cstdlib>

bool SceneFile::load(App& app, const std::string& name, bool startSounds) {
    particles_.clear();
    error_.clear();
    if (!resolveScene(sceneReaderFor(app.assets()), name, data_, error_)) {
        LOG_ERROR("Szene '%s': %s", name.c_str(), error_.c_str());
        return false;
    }
    for (const std::string& w : data_.warnings) LOG_WARN("Szene '%s': %s", name.c_str(), w.c_str());

    Renderer& r = app.renderer();
    r.env = Environment{};  // nichts vom vorigen Level behalten; [post] und [camera] aendern nur, was sie nennen
    if (const Config::Section* s = data_.global("env")) {
        Environment& e = r.env;
        const std::string sky = s->getString("sky", "gradient");
        e.sky = sky == "color" ? Environment::Sky::Color : sky == "cube" ? Environment::Sky::Cube : Environment::Sky::Gradient;
        e.skyColor = s->getVec3("sky_color", e.skyColor);
        e.skyTop = s->getVec3("sky_top", e.skyTop);
        e.skyHorizon = s->getVec3("sky_horizon", e.skyHorizon);
        e.skyGround = s->getVec3("sky_ground", e.skyGround);
        e.cubemap = s->getString("cubemap", e.cubemap);
        e.ambient = s->getFloat("ambient", e.ambient);
        e.exposure = s->getFloat("exposure", e.exposure);
        e.fogDensity = s->getFloat("fog", e.fogDensity);
        e.tonemap = s->getBool("tonemap", e.tonemap);
        if (s->has("fog_color")) {
            e.fogFromSky = false;
            e.fogColor = s->getVec3("fog_color", e.fogColor);
        }
    }
    if (const Config::Section* s = data_.global("post")) {
        PostSettings& p = r.post;
        p.enabled = s->getBool("enabled", true);
        p.bloom = s->getBool("bloom", p.bloom);
        p.bloomThreshold = s->getFloat("bloom_threshold", p.bloomThreshold);
        p.bloomStrength = s->getFloat("bloom_strength", p.bloomStrength);
        p.vignette = s->getFloat("vignette", p.vignette);
        p.fxaa = s->getBool("fxaa", p.fxaa);
        // passes = post_pixel, post_grayscale   param_size = 4  (-> u_size)
        if (s->has("passes")) {
            p.passes.clear();
            std::string list = s->getString("passes");
            for (size_t a = 0; a < list.size();) {
                size_t c = list.find(',', a);
                if (c == std::string::npos) c = list.size();
                std::string n = list.substr(a, c - a);
                const size_t b = n.find_first_not_of(" \t"), e = n.find_last_not_of(" \t");
                n = b == std::string::npos ? std::string() : n.substr(b, e - b + 1);
                if (!n.empty()) p.passes.push_back(n);
                a = c + 1;
            }
        }
        p.params.clear();
        for (const auto& kv : s->entries)
            if (kv.first.rfind("param_", 0) == 0) p.params.push_back({kv.first.substr(6), glm::vec4(std::strtof(kv.second.c_str(), nullptr), 0, 0, 0), 1});
    }
    if (const Config::Section* s = data_.global("camera")) {
        app.camera.pos = s->getVec3("pos", app.camera.pos);
        app.camera.fov = s->getFloat("fov", app.camera.fov);
        if (s->has("look_at")) app.camera.lookAt(app.camera.pos, s->getVec3("look_at"));
    }

    std::vector<Light> lights;
    for (const SceneNode& n : data_.nodes) {
        const Config::Section& s = n.params;
        const glm::vec3 at = glm::vec3(n.world[3]);
        if (n.type == "light") {
            Light l;
            const std::string type = s.getString("type", "directional");
            l.type = type == "point" ? Light::Type::Point : type == "spot" ? Light::Type::Spot : Light::Type::Directional;
            l.color = s.getVec3("color", l.color);
            l.intensity = s.getFloat("intensity", l.type == Light::Type::Directional ? 3.0f : 20.0f);
            l.position = at;
            const glm::vec3 d = glm::mat3(n.world) * s.getVec3("dir", l.direction);
            l.direction = glm::length(d) > 1e-6f ? glm::normalize(d) : l.direction;
            l.range = s.getFloat("range", l.range);
            l.innerAngle = s.getFloat("inner", l.innerAngle);
            l.outerAngle = s.getFloat("outer", l.outerAngle);
            l.castShadow = s.getBool("shadow", false);
            lights.push_back(l);
        } else if (n.type == "particles") {
            const ParticleConfig* pc = app.resources().particles(s.getString("effect", sceneElementName(s.name)));
            if (!pc) continue;
            auto ps = std::make_unique<ParticleSystem>(*pc, static_cast<unsigned>(particles_.size()) + 1u);
            ps->position = at;
            particles_.push_back(std::move(ps));
        } else if (n.type == "sound") {
            if (!startSounds) continue;
            const std::string file = s.getString("file", sceneElementName(s.name));
            const float vol = s.getFloat("volume", 1.0f);
            if (s.has("pos")) app.audio().play3d(file, at, vol);
            else app.audio().play(file, vol);
        }
    }
    r.setLights(lights);
    return true;
}

void SceneFile::draw(App& app) {
    int id = 0;
    for (const SceneNode& n : data_.nodes) {
        const Config::Section& s = n.params;
        if (n.type == "box") {
            app.box(n.world, s.getString("texture"), s.getVec3("color", glm::vec3(1.0f)), s.getFloat("uv", 1.0f), s.getString("material"));
        } else if (n.type == "sphere") {
            app.shape(Shape::Sphere, n.world, s.getString("material"), s.getVec3("color", glm::vec3(1.0f)), s.getString("texture"));
        } else if (n.type == "shape") {
            Shape sh = Shape::Cube;
            if (!shapeFromName(s.getString("shape", "cube"), sh)) continue;
            app.shape(sh, n.world, s.getString("material"), s.getVec3("color", glm::vec3(1.0f)), s.getString("texture"));
        } else if (n.type == "model") {
            app.model(s.getString("file"), n.world, s.getString("clip"), 100 + id++, s.getString("material"));
        }
    }
    for (auto& p : particles_) {
        p->update(app.dt());
        app.renderer().drawParticles(*p);
    }
}
