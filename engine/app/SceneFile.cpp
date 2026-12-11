#include "app/SceneFile.h"

#include "core/Log.h"

#include <glm/gtc/constants.hpp>

namespace {
// Section-Name = Typ, optional gefolgt von Leerzeichen und einem Namen: "box", "box boden". "boxes" ist KEIN Typ "box".
bool isType(const std::string& name, const char* type) {
    const size_t n = std::char_traits<char>::length(type);
    return name.compare(0, n, type) == 0 && (name.size() == n || name[n] == ' ');
}
std::string tail(const std::string& name, size_t typeLen) {
    return name.size() > typeLen + 1 ? name.substr(typeLen + 1) : std::string();
}
std::vector<const Config::Section*> ofType(const Config& cfg, const char* type) {
    std::vector<const Config::Section*> out;
    for (const Config::Section& s : cfg.sections())
        if (isType(s.name, type)) out.push_back(&s);
    return out;
}
}  // namespace

bool SceneFile::load(App& app, const std::string& name, bool startSounds) {
    std::string text;
    if (!app.assets().readText("scenes/" + name + ".scene", text)) {
        LOG_ERROR("Szene nicht gefunden: scenes/%s.scene", name.c_str());
        return false;
    }
    config_ = Config();
    particles_.clear();
    config_.parse(text);

    Renderer& r = app.renderer();
    r.env = Environment{};  // nichts vom vorigen Level behalten; [post] und [camera] aendern nur, was sie nennen
    if (const Config::Section* s = config_.find("env")) {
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
    if (const Config::Section* s = config_.find("post")) {
        PostSettings& p = r.post;
        p.enabled = s->getBool("enabled", true);
        p.bloom = s->getBool("bloom", p.bloom);
        p.bloomThreshold = s->getFloat("bloom_threshold", p.bloomThreshold);
        p.bloomStrength = s->getFloat("bloom_strength", p.bloomStrength);
        p.vignette = s->getFloat("vignette", p.vignette);
        p.fxaa = s->getBool("fxaa", p.fxaa);
    }
    if (const Config::Section* s = config_.find("camera")) {
        app.camera.pos = s->getVec3("pos", app.camera.pos);
        app.camera.fov = s->getFloat("fov", app.camera.fov);
        if (s->has("look_at")) app.camera.lookAt(app.camera.pos, s->getVec3("look_at"));
    }

    std::vector<Light> lights;
    for (const Config::Section* s : ofType(config_, "light")) {
        Light l;
        const std::string type = s->getString("type", "directional");
        l.type = type == "point" ? Light::Type::Point : type == "spot" ? Light::Type::Spot : Light::Type::Directional;
        l.color = s->getVec3("color", l.color);
        l.intensity = s->getFloat("intensity", l.type == Light::Type::Directional ? 3.0f : 20.0f);
        l.position = s->getVec3("pos", l.position);
        l.direction = s->getVec3("dir", l.direction);
        l.range = s->getFloat("range", l.range);
        l.innerAngle = s->getFloat("inner", l.innerAngle);
        l.outerAngle = s->getFloat("outer", l.outerAngle);
        l.castShadow = s->getBool("shadow", false);
        lights.push_back(l);
    }
    r.setLights(lights);

    for (const Config::Section* s : ofType(config_, "particles")) {
        const ParticleConfig* pc = app.resources().particles(s->getString("effect", tail(s->name, 9)));
        if (!pc) continue;
        auto ps = std::make_unique<ParticleSystem>(*pc, static_cast<unsigned>(particles_.size()) + 1u);
        ps->position = s->getVec3("pos");
        particles_.push_back(std::move(ps));
    }
    for (const Config::Section* s : ofType(config_, "sound")) {
        if (!startSounds) continue;
        const std::string file = s->getString("file", tail(s->name, 5));
        const float vol = s->getFloat("volume", 1.0f);
        if (s->has("pos")) app.audio().play3d(file, s->getVec3("pos"), vol);
        else app.audio().play(file, vol);
    }
    return true;
}

void SceneFile::draw(App& app) {
    int id = 0;
    for (const Config::Section& s : config_.sections()) {
        if (isType(s.name, "box")) {
            app.box(s.getVec3("pos"), s.getVec3("size", glm::vec3(1.0f)), s.getString("texture"), s.getVec3("color", glm::vec3(1.0f)),
                    s.getFloat("uv", 1.0f), s.getString("material"));
        } else if (isType(s.name, "sphere")) {
            app.sphere(s.getVec3("pos"), s.getFloat("diameter", 1.0f), s.getString("material"), s.getVec3("color", glm::vec3(1.0f)));
        } else if (isType(s.name, "model")) {
            const float yaw = s.getFloat("yaw", 0.0f) * glm::pi<float>() / 180.0f;
            app.model(s.getString("file"), s.getVec3("pos"), yaw, s.getString("clip"), s.getFloat("scale", 1.0f), 100 + id++,
                      s.getString("material"));
        }
    }
    for (auto& p : particles_) {
        p->update(app.dt());
        app.renderer().drawParticles(*p);
    }
}
