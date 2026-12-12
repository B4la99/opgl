#include "renderer/Renderer.h"
#include "core/Math.h"

#include "core/Log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace {

GpuMesh buildMesh(const MeshData& m) {
    return GpuMesh(m.vertices, m.indices);
}

glm::vec3 toLinear(const glm::vec3& c) {
    return glm::pow(glm::max(c, glm::vec3(0.0f)), glm::vec3(2.2f));
}

// Ohne Dateien trotzdem benutzbar: eingebaute Werte, falls materials/default.mat fehlt
Material builtinDefault() {
    Material m;
    m.name = "default";
    m.shader = "pbr";
    m.roughness = 0.8f;
    return m;
}
Material builtinUnlit() {
    Material m;
    m.name = "unlit";
    m.shader = "unlit";
    m.castShadow = false;
    return m;
}

}  // namespace

Renderer::Renderer(const AssetFiles& assets, Resources* resources)
    : assets_(assets), cube_(buildMesh(makeUnitCube())), quad_(buildMesh(makeUnitQuad())), sphere_(buildMesh(makeUnitSphere())) {
    if (resources) {
        resources_ = resources;
    } else {
        ownedResources_ = std::make_unique<Resources>(assets_);
        resources_ = ownedResources_.get();
    }
    if (const char* e = std::getenv("OPGL_NO_INSTANCING")) instancing = !(e[0] && e[0] != '0');  // zum Vergleichen/Fehlersuchen
    defaultMaterial_ = builtinDefault();
    unlitMaterial_ = builtinUnlit();

    std::string err;
    for (const char* name : {"pbr", "unlit", "depth", "particle"}) {
        auto s = Shader::fromAssets(assets_, name, err);
        if (!s) throw std::runtime_error("Shader '" + std::string(name) + "' konnte nicht geladen werden: " + err);
        shaders_[name] = std::move(s);
    }
    hud_ = Shader::fromAssets(assets_, "hud", err);
    if (!hud_) throw std::runtime_error("Shader 'hud': " + err);
    sky_ = Shader::fromAssets(assets_, "sky", err);
    if (!sky_) throw std::runtime_error("Shader 'sky': " + err);
    ui_ = Shader::fromAssets(assets_, "ui", err);
    if (!ui_) throw std::runtime_error("Shader 'ui': " + err);

    glGenBuffers(1, &instanceVbo_);
    glGenVertexArrays(1, &particleVao_);
    glGenBuffers(1, &particleVbo_);
    glBindVertexArray(particleVao_);
    glBindBuffer(GL_ARRAY_BUFFER, particleVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 9 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 9 * sizeof(float), reinterpret_cast<void*>(5 * sizeof(float)));
    glBindVertexArray(0);

    glGenVertexArrays(1, &uiVao_);
    glGenBuffers(1, &uiVbo_);
    glBindVertexArray(uiVao_);
    glBindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    glBindVertexArray(0);

    glGenVertexArrays(1, &emptyVao_);
    lights_.push_back(Light::sun(glm::vec3(-0.4f, -1.0f, -0.3f), glm::vec3(1.0f, 0.96f, 0.9f), 3.0f, false));

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_MULTISAMPLE);
}

Renderer::~Renderer() {
    releasePostTargets();
    if (shadowFbo_) glDeleteFramebuffers(1, &shadowFbo_);
    if (shadowTex_) glDeleteTextures(1, &shadowTex_);
    if (emptyVao_) glDeleteVertexArrays(1, &emptyVao_);
    if (particleVao_) glDeleteVertexArrays(1, &particleVao_);
    if (particleVbo_) glDeleteBuffers(1, &particleVbo_);
    if (instanceVbo_) glDeleteBuffers(1, &instanceVbo_);
    if (uiVao_) glDeleteVertexArrays(1, &uiVao_);
    if (uiVbo_) glDeleteBuffers(1, &uiVbo_);
}

bool Renderer::reloadShaders() {
    bool ok = true;
    instShaders_.clear();  // werden bei Bedarf neu gebaut
    noInstancing_.clear();
    std::string err;
    for (auto& kv : shaders_) {
        auto s = Shader::fromAssets(assets_, kv.first, err);
        if (s) kv.second = std::move(s);
        else {
            LOG_ERROR("%s", err.c_str());
            ok = false;
        }
    }
    for (auto it = failedShaders_.begin(); it != failedShaders_.end();) {  // frueher fehlerhafte nochmal versuchen
        auto s = Shader::fromAssets(assets_, it->first, err);
        if (s) {
            shaders_[it->first] = std::move(s);
            it = failedShaders_.erase(it);
        } else {
            ++it;
        }
    }
    if (auto s = Shader::fromAssets(assets_, "hud", err)) hud_ = std::move(s); else { LOG_ERROR("%s", err.c_str()); ok = false; }
    if (auto s = Shader::fromAssets(assets_, "sky", err)) sky_ = std::move(s); else { LOG_ERROR("%s", err.c_str()); ok = false; }
    if (auto s = Shader::fromAssets(assets_, "ui", err)) ui_ = std::move(s); else { LOG_ERROR("%s", err.c_str()); ok = false; }
    postBright_.reset();  // ensurePostTargets() laedt die Post-Shader im naechsten Frame neu
    postBlur_.reset();
    postComposite_.reset();
    postFxaa_.reset();
    postCustom_.clear();
    postCustomFailed_.clear();
    postBroken_ = false;
    return ok;
}

Shader* Renderer::shader(const std::string& name) {
    auto it = shaders_.find(name);
    if (it != shaders_.end()) return it->second.get();
    if (!failedShaders_.count(name)) {
        std::string err;
        auto s = Shader::fromAssets(assets_, name, err);
        if (s) {
            Shader* raw = s.get();
            shaders_[name] = std::move(s);
            return raw;
        }
        LOG_ERROR("%s -- Ersatz: pbr", err.c_str());
        failedShaders_[name] = true;
    }
    return shaders_["pbr"].get();
}

Shader* Renderer::instancedShader(const std::string& name) {
    auto it = instShaders_.find(name);
    if (it != instShaders_.end()) return it->second.get();
    if (noInstancing_.count(name)) return nullptr;
    std::string err;
    auto s = Shader::fromAssets(assets_, name, err, true);
    if (!s) {
        noInstancing_.insert(name);
        if (err.find("keine Instancing") == std::string::npos) LOG_WARN("Instancing-Variante: %s", err.c_str());  // sonst still: eigener Shader ohne Unterstuetzung
        return nullptr;
    }
    Shader* raw = s.get();
    instShaders_[name] = std::move(s);
    return raw;
}

void Renderer::setLights(const std::vector<Light>& lights) {
    lights_ = lights;
    if (lights_.size() > static_cast<size_t>(kMaxLights)) {
        LOG_WARN("Mehr als %d Lichter, der Rest wird ignoriert", kMaxLights);
        lights_.resize(kMaxLights);
    }
}

void Renderer::beginFrame(int w, int h, const glm::vec3& clearColor) {
    width_ = w > 0 ? w : 1;
    height_ = h > 0 ? h : 1;
    clearColor_ = clearColor;
    items_.clear();
    particleBatches_.clear();
    pending_ = true;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    glClearColor(clearColor.r, clearColor.g, clearColor.b, 1.0f);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
}

void Renderer::setCamera(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& cameraPos) {
    view_ = view;
    proj_ = projection;
    viewProj_ = projection * view;
    camPos_ = cameraPos;
}

// ---- Befehle sammeln --------------------------------------------------------------------------------------

void Renderer::pushItem(Item&& item) {
    item.sortDistance = glm::length(glm::vec3(item.model[3]) - camPos_);
    items_.push_back(std::move(item));
}

void Renderer::drawBox(const glm::vec3& center, const glm::vec3& size, const glm::vec3& color, const Texture* texture, float uvScale,
                       const Material* material) {
    Item it;
    it.mesh = &cube_;
    it.model = glm::translate(glm::mat4(1.0f), center) * glm::scale(glm::mat4(1.0f), size);
    it.material = material;
    it.ov.color = glm::vec4(toLinear(color), 1.0f);
    it.ov.albedo = texture;
    it.ov.uvScale = uvScale;
    it.ov.triplanar = true;
    pushItem(std::move(it));
}

void Renderer::drawBox(const glm::mat4& transform, const glm::vec3& color, const Texture* texture, float uvScale, const Material* material) {
    Item it;
    it.mesh = &cube_;
    it.model = transform;
    it.material = material;
    it.ov.color = glm::vec4(toLinear(color), 1.0f);
    it.ov.albedo = texture;
    it.ov.uvScale = uvScale;
    it.ov.triplanar = true;
    pushItem(std::move(it));
}

void Renderer::drawSphere(const glm::vec3& center, float diameter, const Material* material, const glm::vec3& color) {
    Item it;
    it.mesh = &sphere_;
    it.model = glm::translate(glm::mat4(1.0f), center) * glm::scale(glm::mat4(1.0f), glm::vec3(diameter));
    it.material = material;
    it.ov.color = glm::vec4(toLinear(color), 1.0f);
    pushItem(std::move(it));
}

void Renderer::drawMesh(const GpuMesh& mesh, const glm::mat4& transform, const Material* material, const Overrides& overrides,
                        const std::vector<glm::mat4>* joints) {
    Item it;
    it.mesh = &mesh;
    it.model = transform;
    it.material = material;
    it.ov = overrides;
    if (joints) it.joints = *joints;
    pushItem(std::move(it));
}

void Renderer::drawModel(const Resources::GpuModel& model, const glm::mat4& transform, const glm::vec3& tint,
                         const std::vector<glm::mat4>* joints, const Material* material) {
    const bool haveJoints = joints && !joints->empty();
    for (size_t i = 0; i < model.meshes.size(); ++i) {
        const MeshData& md = model.data.meshes[i];
        const Resources::MeshSurface& sf = model.surfaces[i];
        Item it;
        it.mesh = &model.meshes[i];
        it.model = transform;
        it.material = material;
        it.ov.color = sf.color * glm::vec4(toLinear(tint), 1.0f);
        for (int t = 0; t < 4; ++t) it.tex[t] = sf.tex[t];
        it.metallic = sf.metallic;
        it.roughness = sf.roughness;
        it.emissive = sf.emissive;
        it.cullOverride = sf.doubleSided ? static_cast<int>(Material::Cull::None) : -1;
        it.blendOverride = sf.blend ? static_cast<int>(Material::Blend::Alpha) : -1;
        if (md.skinned && haveJoints) it.joints = *joints;
        pushItem(std::move(it));
    }
}

void Renderer::drawLine(const glm::vec3& from, const glm::vec3& to, const glm::vec3& color, float thickness) {
    const glm::vec3 d = to - from;
    const float len = glm::length(d);
    if (len < 1e-4f) return;
    const glm::vec3 dir = d / len;
    const glm::vec3 up = std::fabs(dir.y) > 0.95f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
    const glm::vec3 x = glm::normalize(glm::cross(up, dir));
    const glm::vec3 y = glm::cross(dir, x);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(x * thickness, 0.0f);
    m[1] = glm::vec4(y * thickness, 0.0f);
    m[2] = glm::vec4(dir * len, 0.0f);
    m[3] = glm::vec4((from + to) * 0.5f, 1.0f);

    Item it;
    it.mesh = &cube_;
    it.model = m;
    it.material = resources_->material("unlit");
    if (!it.material) it.material = &unlitMaterial_;
    it.ov.color = glm::vec4(toLinear(color), 1.0f);
    it.cullOverride = static_cast<int>(Material::Cull::None);
    pushItem(std::move(it));
}

void Renderer::drawParticles(const ParticleSystem& system) {
    const auto& list = system.particles();
    if (list.empty()) return;
    const ParticleConfig& cfg = system.config();
    ParticleBatch batch;
    batch.additive = cfg.additive;
    batch.texture = cfg.texture.empty() ? nullptr : &resources_->texture(cfg.texture, true);

    const glm::vec3 right(view_[0][0], view_[1][0], view_[2][0]);
    const glm::vec3 up(view_[0][1], view_[1][1], view_[2][1]);
    std::vector<const Particle*> order;
    order.reserve(list.size());
    for (const Particle& p : list) order.push_back(&p);
    if (!cfg.additive) {  // Alpha: hinten nach vorn
        const glm::vec3 fwd = -glm::vec3(view_[0][2], view_[1][2], view_[2][2]);
        std::sort(order.begin(), order.end(), [&](const Particle* a, const Particle* b) { return glm::dot(a->pos, fwd) > glm::dot(b->pos, fwd); });
    }
    batch.vertices.reserve(order.size() * 6 * 9);
    for (const Particle* p : order) {
        const float t = std::clamp(p->age / p->life, 0.0f, 1.0f);
        const float size = p->size0 + (p->size1 - p->size0) * t;
        glm::vec4 c = p->c0 + (p->c1 - p->c0) * t;
        const glm::vec3 lin = toLinear(glm::vec3(c));
        const glm::vec3 r = right * (size * 0.5f), u = up * (size * 0.5f);
        const glm::vec3 corners[4] = {p->pos - r - u, p->pos + r - u, p->pos + r + u, p->pos - r + u};
        const glm::vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int idx : {0, 1, 2, 0, 2, 3}) {
            const float v[9] = {corners[idx].x, corners[idx].y, corners[idx].z, uvs[idx].x, uvs[idx].y, lin.x, lin.y, lin.z, c.a};
            batch.vertices.insert(batch.vertices.end(), v, v + 9);
        }
    }
    particleBatches_.push_back(std::move(batch));
}

// ---- Schatten ---------------------------------------------------------------------------------------------

void Renderer::setupShadowTarget() {
    const int size = std::clamp(shadowMapSize, 256, 8192);
    if (shadowFbo_ && size == shadowSize_) return;
    if (shadowFbo_) glDeleteFramebuffers(1, &shadowFbo_);
    if (shadowTex_) glDeleteTextures(1, &shadowTex_);
    shadowSize_ = size;
    glGenTextures(1, &shadowTex_);
    glBindTexture(GL_TEXTURE_2D, shadowTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[4] = {1.0f, 1.0f, 1.0f, 1.0f};  // ausserhalb der Karte: kein Schatten
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);

    glGenFramebuffers(1, &shadowFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex_, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        LOG_ERROR("Schatten-Framebuffer unvollstaendig, Schatten aus");
        shadowsEnabled = false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool Renderer::buildShadowMatrix() {
    shadowLight_ = -1;
    for (size_t i = 0; i < lights_.size(); ++i)
        if (lights_[i].type == Light::Type::Directional && lights_[i].castShadow) {
            shadowLight_ = static_cast<int>(i);
            break;
        }
    if (shadowLight_ < 0) return false;

    const glm::vec3 L = glm::normalize(lights_[static_cast<size_t>(shadowLight_)].direction);
    const glm::vec3 up = std::fabs(L.y) > 0.99f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
    const glm::vec3 camFwd = -glm::vec3(view_[0][2], view_[1][2], view_[2][2]);
    const float R = std::max(shadowDistance * 0.5f, 1.0f);
    glm::vec3 center = camPos_ + camFwd * R;

    // Mittelpunkt auf das Texelraster einrasten, damit Schatten beim Bewegen nicht flimmern
    const glm::mat4 rot = glm::lookAt(glm::vec3(0.0f), L, up);
    glm::vec3 p = glm::vec3(rot * glm::vec4(center, 1.0f));
    const float texel = 2.0f * R / static_cast<float>(shadowSize_);
    p.x = std::round(p.x / texel) * texel;
    p.y = std::round(p.y / texel) * texel;
    center = glm::vec3(glm::inverse(rot) * glm::vec4(p, 1.0f));

    const glm::mat4 v = glm::lookAt(center - L * (R * 2.0f), center, up);
    const glm::mat4 o = glm::ortho(-R, R, -R, R, 0.1f, R * 4.0f);
    lightViewProj_ = o * v;
    return true;
}

void Renderer::renderShadowPass() {
    shadowActive_ = false;
    if (!shadowsEnabled) return;
    setupShadowTarget();
    if (!shadowsEnabled || !buildShadowMatrix()) return;

    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glViewport(0, 0, shadowSize_, shadowSize_);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);

    Shader& s = *shaders_["depth"];
    s.use();
    s.setMat4("uLightViewProj", lightViewProj_);
    struct Caster {
        const Item* item;
        bool cullNone;
    };
    std::vector<Caster> casters;
    for (const Item& it : items_) {
        if (!it.mesh) continue;
        const Material* mat = it.material ? it.material : resources_->material("default");
        if (!mat) mat = &defaultMaterial_;
        const bool blend = it.blendOverride >= 0 ? it.blendOverride != 0 : mat->blend != Material::Blend::Off;
        if (!mat->castShadow || blend) continue;
        const bool cullNone = it.cullOverride >= 0 ? it.cullOverride == static_cast<int>(Material::Cull::None) : mat->cull == Material::Cull::None;
        casters.push_back({&it, cullNone});
    }
    Shader* inst = instancing ? instancedShader("depth") : nullptr;
    if (inst)  // gleiche Meshes nebeneinander (Reihenfolge im Schattenpass ist egal)
        std::stable_sort(casters.begin(), casters.end(), [](const Caster& a, const Caster& b) {
            if (a.item->joints.empty() != b.item->joints.empty()) return a.item->joints.empty();
            if (a.item->mesh != b.item->mesh) return a.item->mesh < b.item->mesh;
            return a.cullNone < b.cullNone;
        });
    for (size_t i = 0; i < casters.size();) {
        const Caster& c = casters[i];
        size_t j = i + 1;
        if (inst && c.item->joints.empty())
            while (j < casters.size() && casters[j].item->joints.empty() && casters[j].item->mesh == c.item->mesh && casters[j].cullNone == c.cullNone) ++j;
        if (c.cullNone) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
        if (j - i >= 2) {
            inst->use();
            inst->setMat4("uLightViewProj", lightViewProj_);
            inst->setInt("uSkinned", 0);
            instanceScratch_.clear();
            for (size_t k = i; k < j; ++k) instanceScratch_.push_back(casters[k].item->model);
            glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(glm::mat4) * instanceScratch_.size()), instanceScratch_.data(), GL_STREAM_DRAW);
            c.item->mesh->drawInstanced(instanceVbo_, static_cast<int>(instanceScratch_.size()));
            s.use();  // danach wieder das normale Tiefen-Programm
        } else {
            const Item& it = *c.item;
            s.setMat4("uModel", it.model);
            const bool skinned = !it.joints.empty();
            s.setInt("uSkinned", skinned ? 1 : 0);
            if (skinned) s.setMat4Array("uJoints", it.joints.data(), static_cast<int>(std::min<size_t>(it.joints.size(), kMaxJoints)));
            it.mesh->draw();
        }
        i = j;
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    shadowActive_ = true;
}

// ---- Himmel -----------------------------------------------------------------------------------------------

void Renderer::renderSky() {
    const Texture* cube = nullptr;
    if (env.sky == Environment::Sky::Cube) cube = resources_->cubemap(env.cubemap);
    int mode = env.sky == Environment::Sky::Color ? 1 : 0;
    if (env.sky == Environment::Sky::Cube && cube) mode = 2;

    glm::vec3 sunDir(0.0f, 1.0f, 0.0f), sunColor(0.0f);
    for (const Light& l : lights_)
        if (l.type == Light::Type::Directional) {
            sunDir = -glm::normalize(l.direction);
            sunColor = l.color * std::min(l.intensity / 3.0f, 1.5f);
            break;
        }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    sky_->use();
    sky_->setMat4("uInvViewProj", glm::inverse(viewProj_));
    sky_->setVec3("uCamPos", camPos_);
    sky_->setInt("uSkyMode", mode);
    sky_->setVec3("uSkyTop", toLinear(env.skyTop));
    sky_->setVec3("uSkyHorizon", toLinear(env.skyHorizon));
    sky_->setVec3("uSkyGround", toLinear(env.skyGround));
    sky_->setVec3("uSkyColor", toLinear(env.skyColor));
    sky_->setVec3("uSunDir", sunDir);
    sky_->setVec3("uSunColor", sunColor);
    sky_->setFloat("uExposure", env.exposure);
    sky_->setInt("uTonemap", tonemapMode());
    sky_->setInt("uSkyCube", 6);
    if (cube) cube->bind(6);
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

// ---- Zeichnen ---------------------------------------------------------------------------------------------

void Renderer::applyFrameUniforms(const Shader& s) {
    const float density = fogDensity >= 0.0f ? fogDensity : env.fogDensity;
    glm::vec3 fog = toLinear(env.fogColor);
    if (env.fogFromSky) fog = toLinear(env.sky == Environment::Sky::Color ? env.skyColor : env.skyHorizon);

    s.setMat4("uViewProj", viewProj_);
    s.setMat4("uView", view_);
    s.setVec3("uCamPos", camPos_);
    s.setFloat("uTime", time_);
    s.setFloat("uExposure", env.exposure);
    s.setInt("uTonemap", tonemapMode());
    s.setFloat("uAmbient", env.ambient);
    s.setVec3("uSkyTop", toLinear(env.skyTop));
    s.setVec3("uSkyHorizon", toLinear(env.skyHorizon));
    s.setVec3("uSkyGround", toLinear(env.skyGround));
    s.setVec3("uFogColor", fog);
    s.setFloat("uFogDensity", density);

    const bool cube = env.sky == Environment::Sky::Cube && resources_->cubemap(env.cubemap);
    s.setInt("uHasSkyCube", cube ? 1 : 0);
    s.setInt("uSkyCube", 6);
    s.setInt("uShadowMap", 7);
    s.setInt("uShadowOn", shadowActive_ ? 1 : 0);
    s.setInt("uShadowLight", shadowActive_ ? shadowLight_ : -1);
    s.setMat4("uLightViewProj", lightViewProj_);
    s.setFloat("uShadowTexel", 1.0f / static_cast<float>(std::max(shadowSize_, 1)));
    s.setFloat("uShadowBias", shadowBias);

    s.setInt("uNumLights", static_cast<int>(lights_.size()));
    for (size_t i = 0; i < lights_.size(); ++i) {
        const Light& l = lights_[i];
        const std::string n = "[" + std::to_string(i) + "]";
        s.setInt("uLightType" + n, static_cast<int>(l.type));
        s.setVec3("uLightColor" + n, toLinear(l.color) * l.intensity);
        s.setVec3("uLightPos" + n, l.position);
        s.setVec3("uLightDir" + n, glm::normalize(l.direction));
        s.setFloat("uLightRange" + n, l.range);
        s.setVec4("uLightCone" + n, glm::vec4(std::cos(glm::radians(l.innerAngle)), std::cos(glm::radians(l.outerAngle)), 0.0f, 0.0f));
    }
}

void Renderer::drawShape(Shape shape, const glm::mat4& transform, const Material* material, const Overrides& overrides) {
    auto it = shapes_.find(shape);
    if (it == shapes_.end()) it = shapes_.emplace(shape, std::make_unique<GpuMesh>(buildMesh(makeShape(shape)))).first;
    Item item;
    item.mesh = it->second.get();
    item.model = transform;
    item.material = material;
    item.ov = overrides;
    if (shapeIsFlat(shape)) item.cullOverride = static_cast<int>(Material::Cull::None);
    pushItem(std::move(item));
}

void Renderer::drawCallback(std::function<void()> fn) {
    Item it;
    it.callback = std::move(fn);
    items_.push_back(std::move(it));
    pending_ = true;
}

namespace {
// Reihenfolge fuer Gruppierung: gleiche Eintraege liegen nebeneinander. Gleich (0) = in einem Instancing-Aufruf zeichenbar.
template <class T>
int cmp(const T& a, const T& b) {
    return a < b ? -1 : (b < a ? 1 : 0);
}
}  // namespace

bool Renderer::batchable(const Item& it) { return !it.callback && it.mesh && it.joints.empty() && it.ov.params.empty(); }

int Renderer::batchCompare(const Item& a, const Item& b, const Material* ma, const Material* mb) {
    int c;
    if ((c = cmp(ma, mb))) return c;
    if ((c = cmp(a.mesh, b.mesh))) return c;
    if ((c = cmp(a.cullOverride, b.cullOverride))) return c;
    if ((c = cmp(a.blendOverride, b.blendOverride))) return c;
    if ((c = cmp(a.ov.albedo, b.ov.albedo))) return c;
    for (int i = 0; i < 4; ++i)
        if ((c = cmp(a.ov.color[i], b.ov.color[i]))) return c;
    for (int i = 0; i < 3; ++i)
        if ((c = cmp(a.ov.emissive[i], b.ov.emissive[i])) || (c = cmp(a.emissive[i], b.emissive[i]))) return c;
    if ((c = cmp(a.ov.uvScale, b.ov.uvScale))) return c;
    if ((c = cmp(a.ov.triplanar, b.ov.triplanar))) return c;
    if ((c = cmp(a.metallic, b.metallic))) return c;
    if ((c = cmp(a.roughness, b.roughness))) return c;
    for (int i = 0; i < 4; ++i)
        if ((c = cmp(a.tex[i], b.tex[i]))) return c;
    return 0;
}

void Renderer::drawItem(const Item& it, const glm::mat4* instances, int instanceCount) {
    if (it.callback) {
        it.callback();
        return;
    }
    const Material* mat = it.material ? it.material : resources_->material("default");
    if (!mat) mat = &defaultMaterial_;
    Shader* sp = instances ? instancedShader(mat->shader) : shader(mat->shader);
    if (!sp) sp = shader(mat->shader);  // (Aufrufer prueft vorher; Sicherheitsnetz)
    const Shader& s = *sp;
    s.use();
    if (s.frameStamp != frame_) {
        applyFrameUniforms(s);
        s.frameStamp = frame_;
    }

    // Zustand
    const Material::Cull cull = it.cullOverride >= 0 ? static_cast<Material::Cull>(it.cullOverride) : mat->cull;
    const Material::Blend blend = it.blendOverride >= 0 ? static_cast<Material::Blend>(it.blendOverride) : mat->blend;
    switch (cull) {
        case Material::Cull::None: glDisable(GL_CULL_FACE); break;
        case Material::Cull::Front: glEnable(GL_CULL_FACE); glCullFace(GL_FRONT); break;
        case Material::Cull::Back: glEnable(GL_CULL_FACE); glCullFace(GL_BACK); break;
    }
    if (blend == Material::Blend::Off) {
        glDisable(GL_BLEND);
    } else {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, blend == Material::Blend::Add ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    }
    if (mat->depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (mat->wireframe) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    glDepthMask(mat->depthWrite && it.blendOverride < 0 ? GL_TRUE : GL_FALSE);

    // Objekt
    if (!instances) {
        s.setMat4("uModel", it.model);
        s.setMat3("uNormalMat", glm::transpose(glm::inverse(glm::mat3(it.model))));
    }
    const bool skinned = !it.joints.empty();
    s.setInt("uSkinned", skinned ? 1 : 0);
    if (skinned) s.setMat4Array("uJoints", it.joints.data(), static_cast<int>(std::min<size_t>(it.joints.size(), kMaxJoints)));

    s.setVec4("uColor", glm::vec4(toLinear(glm::vec3(mat->color)), mat->color.a) * it.ov.color);
    s.setFloat("uMetallic", it.metallic >= 0.0f ? it.metallic : mat->metallic);
    s.setFloat("uRoughness", it.roughness >= 0.0f ? it.roughness : mat->roughness);
    s.setVec3("uEmissive", mat->emissive + it.emissive + it.ov.emissive);
    s.setFloat("uNormalScale", mat->normalScale);
    s.setInt("uTriplanar", it.ov.triplanar ? 1 : 0);
    s.setFloat("uUvScale", it.ov.uvScale);

    // Texturen: Objekt (glTF/Overrides) vor Material-Datei
    static const char* slotNames[4] = {"albedo", "normal", "orm", "emissive"};
    static const char* samplerNames[4] = {"u_albedo", "u_normal", "u_orm", "u_emissive"};
    static const bool srgb[4] = {true, false, false, true};
    for (int i = 0; i < 4; ++i) {
        const Texture* t = (i == 0 && it.ov.albedo) ? it.ov.albedo : it.tex[i];
        if (!t)
            if (const Material::TextureSlot* ms = mat->findTexture(slotNames[i])) t = &resources_->texture(ms->texture, srgb[i]);
        s.setInt(samplerNames[i], i);
        (t ? t : &resources_->white())->bind(i);
        static const char* hasNames[4] = {"uHasAlbedo", "uHasNormal", "uHasOrm", "uHasEmissive"};
        s.setInt(hasNames[i], t ? 1 : 0);
    }
    int unit = 4;
    for (const Material::TextureSlot& ts : mat->textures) {
        if (ts.slot == "albedo" || ts.slot == "normal" || ts.slot == "orm" || ts.slot == "emissive") continue;
        if (unit >= 6) {
            LOG_WARN("Material %s: mehr als 2 eigene Texturen, '%s' wird ignoriert", mat->name.c_str(), ts.slot.c_str());
            continue;
        }
        s.setInt("u_" + ts.slot, unit);
        resources_->texture(ts.texture, true).bind(unit);
        ++unit;
    }
    for (const Material::Param& p : mat->params) {
        const std::string n = "u_" + p.name;
        switch (p.components) {
            case 1: s.setFloat(n, p.value.x); break;
            case 2: s.setVec2(n, glm::vec2(p.value)); break;
            case 3: s.setVec3(n, glm::vec3(p.value)); break;
            default: s.setVec4(n, p.value); break;
        }
    }

    for (const Material::Param& p : it.ov.params) {
        const std::string n = "u_" + p.name;
        switch (p.components) {
            case 1: s.setFloat(n, p.value.x); break;
            case 2: s.setVec2(n, glm::vec2(p.value)); break;
            case 3: s.setVec3(n, glm::vec3(p.value)); break;
            default: s.setVec4(n, p.value); break;
        }
    }

    // Himmels-Cubemap und Schattenkarte liegen fest auf Einheit 6 und 7
    if (env.sky == Environment::Sky::Cube)
        if (const Texture* c = resources_->cubemap(env.cubemap)) c->bind(6);
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, shadowActive_ ? shadowTex_ : 0);

    if (instances) {
        glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(glm::mat4)) * instanceCount, instances, GL_STREAM_DRAW);
        it.mesh->drawInstanced(instanceVbo_, instanceCount);
    } else {
        it.mesh->draw();
    }
    ++stats_.drawCalls;
    if (mat->wireframe) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

void Renderer::flush() {
    if (!pending_) return;
    pending_ = false;

    renderShadowPass();
    postActive_ = post.enabled && ensurePostTargets();
    if (postActive_) {
        glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
        glViewport(0, 0, width_, height_);
        glDepthMask(GL_TRUE);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    renderSky();

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    std::vector<const Item*> opaque, blended;
    stats_ = Stats{};
    const math::Frustum frustum = math::Frustum::fromViewProj(viewProj_);
    for (const Item& it : items_) {
        if (it.callback) {
            opaque.push_back(&it);
            continue;
        }
        ++stats_.items;
        // Culling: Umkugel des Meshes (nicht bei Skinning - animierte Gelenke koennen ueber die Bounds hinausragen)
        if (cullingEnabled && it.mesh && it.joints.empty() && it.mesh->boundsRadius() > 0.0f) {
            const glm::vec3 c = glm::vec3(it.model * glm::vec4(it.mesh->boundsCenter(), 1.0f));
            const float sx = glm::length(glm::vec3(it.model[0])), sy = glm::length(glm::vec3(it.model[1])), sz = glm::length(glm::vec3(it.model[2]));
            if (!frustum.sphereVisible(c, it.mesh->boundsRadius() * std::max(sx, std::max(sy, sz)))) {
                ++stats_.culled;
                continue;
            }
        }
        ++stats_.drawn;
        const Material* mat = it.material ? it.material : resources_->material("default");
        if (!mat) mat = &defaultMaterial_;
        const bool blend = it.blendOverride >= 0 ? it.blendOverride != 0 : mat->blend != Material::Blend::Off;
        (blend ? blended : opaque).push_back(&it);
    }
    std::stable_sort(blended.begin(), blended.end(), [](const Item* a, const Item* b) { return a->sortDistance > b->sortDistance; });
    // Undurchsichtiges nach Material gruppieren (weniger Shader-/Texturwechsel). drawCallback-Eintraege bleiben
    // Grenzen: Reihenfolge relativ zu ihnen aendert sich nicht, nur innerhalb der Abschnitte dazwischen.
    auto materialOf = [&](const Item* it) {
        const Material* m = it->material ? it->material : resources_->material("default");
        return m ? m : &defaultMaterial_;
    };
    for (size_t i = 0; i < opaque.size();) {
        size_t j = i;
        while (j < opaque.size() && !opaque[j]->callback) ++j;
        std::stable_sort(opaque.begin() + static_cast<std::ptrdiff_t>(i), opaque.begin() + static_cast<std::ptrdiff_t>(j),
                         [&](const Item* a, const Item* b) {
                             const Material *ma = materialOf(a), *mb = materialOf(b);
                             if (ma->shader != mb->shader) return ma->shader < mb->shader;
                             if (ma != mb) return ma < mb;
                             // innerhalb eines Materials: gleiche Objekte nebeneinander (fuer Instancing)
                             return instancing && batchable(*a) && batchable(*b) && batchCompare(*a, *b, ma, mb) < 0;
                         });
        i = j + 1;  // das Callback selbst (falls vorhanden) ueberspringen
    }
    for (size_t i = 0; i < opaque.size();) {
        const Item* a = opaque[i];
        size_t j = i + 1;
        if (instancing && batchable(*a)) {
            const Material* ma = materialOf(a);
            if (instancedShader(ma->shader))
                while (j < opaque.size() && batchable(*opaque[j]) && batchCompare(*a, *opaque[j], ma, materialOf(opaque[j])) == 0) ++j;
        }
        if (j - i >= 2) {
            instanceScratch_.clear();
            for (size_t k = i; k < j; ++k) instanceScratch_.push_back(opaque[k]->model);
            drawItem(*a, instanceScratch_.data(), static_cast<int>(instanceScratch_.size()));
            stats_.instanced += static_cast<int>(j - i);
        } else {
            drawItem(*a);
        }
        i = j;
    }
    for (const Item* it : blended) drawItem(*it);

    if (!particleBatches_.empty()) {
        Shader& ps = *shaders_["particle"];
        ps.use();
        ps.setMat4("uViewProj", viewProj_);
        ps.setFloat("uExposure", env.exposure);
        ps.setInt("uTonemap", tonemapMode());
        ps.setInt("uTex", 0);
        glEnable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        glBindVertexArray(particleVao_);
        glBindBuffer(GL_ARRAY_BUFFER, particleVbo_);
        for (const ParticleBatch& b : particleBatches_) {
            glBlendFunc(GL_SRC_ALPHA, b.additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
            ps.setInt("uHasTex", b.texture ? 1 : 0);
            if (b.texture) b.texture->bind(0);
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(b.vertices.size() * sizeof(float)), b.vertices.data(), GL_STREAM_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(b.vertices.size() / 9));
        }
        glBindVertexArray(0);
        particleBatches_.clear();
        glDepthMask(GL_TRUE);
    }

    items_.clear();
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    if (postActive_) runPost();
    ++frame_;
}

// ---- Nachbearbeitung -----------------------------------------------------------------------------------

void Renderer::releasePostTargets() {
    if (msFbo_) glDeleteFramebuffers(1, &msFbo_);
    if (hdrFbo_) glDeleteFramebuffers(1, &hdrFbo_);
    if (ldrFbo_) glDeleteFramebuffers(1, &ldrFbo_);
    if (ldr2Fbo_) glDeleteFramebuffers(1, &ldr2Fbo_);
    if (ldr2Tex_) glDeleteTextures(1, &ldr2Tex_);
    if (msColor_) glDeleteRenderbuffers(1, &msColor_);
    if (msDepth_) glDeleteRenderbuffers(1, &msDepth_);
    if (hdrTex_) glDeleteTextures(1, &hdrTex_);
    if (ldrTex_) glDeleteTextures(1, &ldrTex_);
    for (int l = 0; l < 2; ++l)
        for (int p = 0; p < 2; ++p) {
            if (bloomFbo_[l][p]) glDeleteFramebuffers(1, &bloomFbo_[l][p]);
            if (bloomTex_[l][p]) glDeleteTextures(1, &bloomTex_[l][p]);
            bloomFbo_[l][p] = bloomTex_[l][p] = 0;
        }
    msFbo_ = hdrFbo_ = ldrFbo_ = ldr2Fbo_ = ldr2Tex_ = msColor_ = msDepth_ = hdrTex_ = ldrTex_ = 0;
    postW_ = postH_ = 0;
}

namespace {
GLuint makeTarget(int w, int h, GLenum internal, GLuint& fbo) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, GL_RGBA, internal == GL_RGBA8 ? GL_UNSIGNED_BYTE : GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    return tex;
}
}  // namespace

bool Renderer::ensurePostTargets() {
    if (postBroken_) return false;
    if (!postBright_) {
        std::string err;
        postBright_ = Shader::fromAssets(assets_, "post_bright", err);
        if (postBright_) postBlur_ = Shader::fromAssets(assets_, "post_blur", err);
        if (postBlur_) postComposite_ = Shader::fromAssets(assets_, "post_composite", err);
        if (postComposite_) postFxaa_ = Shader::fromAssets(assets_, "post_fxaa", err);
        if (!postFxaa_) {
            LOG_ERROR("Nachbearbeitung aus (F5 versucht es erneut): %s", err.c_str());
            postBright_.reset();
            postBlur_.reset();
            postComposite_.reset();
            postFxaa_.reset();
            postBroken_ = true;
            return false;
        }
    }
    if (postW_ == width_ && postH_ == height_ && msFbo_) return true;
    releasePostTargets();
    postW_ = width_;
    postH_ = height_;

    GLint samples = 4, maxSamples = 4;
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    samples = std::min(samples, maxSamples);
    glGenRenderbuffers(1, &msColor_);
    glBindRenderbuffer(GL_RENDERBUFFER, msColor_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA16F, width_, height_);
    glGenRenderbuffers(1, &msDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, msDepth_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, width_, height_);
    glGenFramebuffers(1, &msFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColor_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msDepth_);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

    hdrTex_ = makeTarget(width_, height_, GL_RGBA16F, hdrFbo_);
    ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    ldrTex_ = makeTarget(width_, height_, GL_RGBA8, ldrFbo_);
    ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    ldr2Tex_ = makeTarget(width_, height_, GL_RGBA8, ldr2Fbo_);
    ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    for (int l = 0; l < 2; ++l)
        for (int p = 0; p < 2; ++p) {
            const int w = std::max(width_ >> (l + 1), 1), h = std::max(height_ >> (l + 1), 1);
            bloomTex_[l][p] = makeTarget(w, h, GL_RGBA16F, bloomFbo_[l][p]);
            ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok) {
        LOG_ERROR("Nachbearbeitung: Framebuffer unvollstaendig, aus (F5 versucht es erneut)");
        releasePostTargets();
        postBroken_ = true;
        return false;
    }
    return true;
}

void Renderer::runPost() {
    // MSAA aufloesen
    glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, hdrFbo_);
    glBlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glBindVertexArray(emptyVao_);
    auto triangle = [&] { glDrawArrays(GL_TRIANGLES, 0, 3); };
    auto target = [&](GLuint fbo, int w, int h) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, w, h);
    };

    const bool bloom = post.bloom && post.bloomStrength > 0.0f;
    if (bloom) {
        for (int l = 0; l < 2; ++l) {
            const int w = std::max(width_ >> (l + 1), 1), h = std::max(height_ >> (l + 1), 1);
            target(bloomFbo_[l][0], w, h);
            if (l == 0) {
                postBright_->use();
                postBright_->setInt("uTex", 0);
                postBright_->setFloat("uThreshold", post.bloomThreshold);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, hdrTex_);
            } else {  // verkleinern: Ergebnis der ersten Stufe einfach kopieren/filtern
                postBright_->use();
                postBright_->setInt("uTex", 0);
                postBright_->setFloat("uThreshold", 0.0001f);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, bloomTex_[0][0]);
            }
            triangle();
            postBlur_->use();
            postBlur_->setInt("uTex", 0);
            for (int pass = 0; pass < 2; ++pass) {  // zweimal H+V = breiterer Schein
                target(bloomFbo_[l][1], w, h);
                postBlur_->setVec2("uDir", glm::vec2(1.0f / static_cast<float>(w), 0.0f));
                glBindTexture(GL_TEXTURE_2D, bloomTex_[l][0]);
                triangle();
                target(bloomFbo_[l][0], w, h);
                postBlur_->setVec2("uDir", glm::vec2(0.0f, 1.0f / static_cast<float>(h)));
                glBindTexture(GL_TEXTURE_2D, bloomTex_[l][1]);
                triangle();
            }
        }
    }

    // Eigene Passes sammeln (nicht ladbare werden einmal gemeldet und uebersprungen)
    std::vector<Shader*> custom;
    for (const std::string& name : post.passes) {
        auto f = postCustom_.find(name);
        if (f == postCustom_.end()) {
            if (postCustomFailed_.count(name)) continue;
            std::string err;
            auto sh = Shader::fromAssets(assets_, name, err);
            if (!sh) {
                LOG_ERROR("Post-Pass '%s': %s", name.c_str(), err.c_str());
                postCustomFailed_.insert(name);
                continue;
            }
            f = postCustom_.emplace(name, std::move(sh)).first;
        }
        custom.push_back(f->second.get());
    }
    const int stages = static_cast<int>(custom.size()) + (post.fxaa ? 1 : 0);

    // Zusammensetzen: Szene + Bloom, Tonemapping, Vignette
    target(stages > 0 ? ldrFbo_ : 0, width_, height_);
    postComposite_->use();
    postComposite_->setInt("uScene", 0);
    postComposite_->setInt("uBloom0", 1);
    postComposite_->setInt("uBloom1", 2);
    postComposite_->setFloat("uBloomStrength", bloom ? post.bloomStrength : 0.0f);
    postComposite_->setFloat("uExposure", env.exposure);
    postComposite_->setInt("uTonemap", env.tonemap ? 1 : 0);
    postComposite_->setFloat("uVignette", post.vignette);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrTex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloom ? bloomTex_[0][0] : hdrTex_);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, bloom ? bloomTex_[1][0] : hdrTex_);
    triangle();

    // Danach: eigene Passes, zuletzt FXAA. Zwei Bilder im Wechsel.
    bool inA = true;  // aktuelles Bild liegt in ldrTex_ (A) oder ldr2Tex_ (B)
    int stage = 0;
    const glm::vec2 texel(1.0f / static_cast<float>(width_), 1.0f / static_cast<float>(height_));
    auto nextTarget = [&] {
        ++stage;
        if (stage == stages) target(0, width_, height_);
        else target(inA ? ldr2Fbo_ : ldrFbo_, width_, height_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, inA ? ldrTex_ : ldr2Tex_);
        inA = !inA;
    };
    for (Shader* sh : custom) {
        nextTarget();
        sh->use();
        sh->setInt("uTex", 0);
        sh->setVec2("uTexel", texel);
        sh->setFloat("uTime", time_);
        for (const Material::Param& p : post.params) {
            const std::string n = "u_" + p.name;
            switch (p.components) {
                case 1: sh->setFloat(n, p.value.x); break;
                case 2: sh->setVec2(n, glm::vec2(p.value)); break;
                case 3: sh->setVec3(n, glm::vec3(p.value)); break;
                default: sh->setVec4(n, p.value); break;
            }
        }
        triangle();
    }
    if (post.fxaa) {
        nextTarget();
        postFxaa_->use();
        postFxaa_->setInt("uTex", 0);
        postFxaa_->setVec2("uTexel", texel);
        triangle();
    }

    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
}

// ---- HUD --------------------------------------------------------------------------------------------------

void Renderer::beginHud() {
    flush();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    hud_->use();
}

void Renderer::hudRect(float x, float y, float w, float h, const glm::vec4& color) {
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    const glm::vec4 rect(x / W * 2.0f - 1.0f, 1.0f - (y + h) / H * 2.0f, w / W * 2.0f, h / H * 2.0f);
    hud_->use();
    hud_->setVec4("uRect", rect);
    hud_->setVec4("uColor", color);
    quad_.draw();
}

void Renderer::endHud() {
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

namespace {
void pushQuad(std::vector<float>& v, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) {
    const float q[24] = {x0, y0, u0, v0, x1, y0, u1, v0, x1, y1, u1, v1, x0, y0, u0, v0, x1, y1, u1, v1, x0, y1, u0, v1};
    v.insert(v.end(), q, q + 24);
}
}  // namespace

void Renderer::hudImage(const Texture& tex, float x, float y, float w, float h, const glm::vec4& color, const glm::vec4& uv) {
    std::vector<float> v;
    pushQuad(v, x, y, x + w, y + h, uv.x, uv.y, uv.z, uv.w);
    ui_->use();
    ui_->setVec2("uScreen", glm::vec2(static_cast<float>(width_), static_cast<float>(height_)));
    ui_->setVec4("uColor", color);
    ui_->setInt("uTex", 0);
    tex.bind(0);
    glBindVertexArray(uiVao_);
    glBindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(float)), v.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(v.size() / 4));
    glBindVertexArray(0);
}

void Renderer::hudText(const Font& font, float x, float y, const std::string& utf8, const glm::vec4& color) {
    std::vector<float> v;
    const float inv = 1.0f / static_cast<float>(font.atlasWidth());
    float pen = x;
    const float base = std::round(y + font.ascent());
    for (unsigned cp : Font::decode(utf8)) {
        const Font::Glyph& g = font.glyph(cp);
        const float gx = std::round(pen + g.xoff), gy = base + g.yoff;
        pushQuad(v, gx, gy, gx + (g.x1 - g.x0), gy + (g.y1 - g.y0), g.x0 * inv, g.y0 * inv, g.x1 * inv, g.y1 * inv);
        pen += g.advance;
    }
    if (v.empty()) return;
    ui_->use();
    ui_->setVec2("uScreen", glm::vec2(static_cast<float>(width_), static_cast<float>(height_)));
    ui_->setVec4("uColor", color);
    ui_->setInt("uTex", 0);
    font.atlas().bind(0);
    glBindVertexArray(uiVao_);
    glBindBuffer(GL_ARRAY_BUFFER, uiVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(float)), v.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(v.size() / 4));
    glBindVertexArray(0);
}

void Renderer::hudClip(float x, float y, float w, float h) {
    glEnable(GL_SCISSOR_TEST);
    glScissor(static_cast<GLint>(x), static_cast<GLint>(static_cast<float>(height_) - (y + h)), static_cast<GLsizei>(std::max(w, 0.0f)),
              static_cast<GLsizei>(std::max(h, 0.0f)));
}

void Renderer::hudNoClip() {
    glDisable(GL_SCISSOR_TEST);
}

bool Renderer::readPixels(std::vector<uint8_t>& rgba, int& width, int& height) const {
    width = width_;
    height = height_;
    rgba.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    const size_t row = static_cast<size_t>(width) * 4;
    std::vector<uint8_t> tmp(row);
    for (int y = 0; y < height / 2; ++y) {
        uint8_t* a = rgba.data() + static_cast<size_t>(y) * row;
        uint8_t* b = rgba.data() + static_cast<size_t>(height - 1 - y) * row;
        std::copy(a, a + row, tmp.begin());
        std::copy(b, b + row, a);
        std::copy(tmp.begin(), tmp.end(), b);
    }
    return true;
}
