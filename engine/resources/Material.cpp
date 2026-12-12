#include "resources/Material.h"

#include "core/Config.h"
#include "core/Log.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace {

int parseFloats(const std::string& s, float* out, int maxCount) {
    int n = 0;
    std::stringstream ss(s);
    std::string part;
    while (n < maxCount && std::getline(ss, part, ',')) {
        char* end = nullptr;
        const float v = std::strtof(part.c_str(), &end);
        if (end == part.c_str()) return 0;
        out[n++] = v;
    }
    return n;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

}  // namespace

const Material::TextureSlot* Material::findTexture(const std::string& slot) const {
    for (const TextureSlot& t : textures)
        if (t.slot == slot) return &t;
    return nullptr;
}

bool Material::parse(const std::string& text, Material& out, std::string& error) {
    Config cfg;
    cfg.parse(text);
    Material m;
    m.name = out.name;
    bool sawDepthWrite = false;

    const Config::Section* s = cfg.find("material");
    if (!s) {
        error = "Abschnitt [material] fehlt";
        return false;
    }
    for (const auto& kv : s->entries) {
        const std::string& k = kv.first;
        const std::string v = lower(kv.second);
        if (k == "shader") {
            m.shader = kv.second;
        } else if (k == "cull") {
            m.cull = v == "none" ? Cull::None : v == "front" ? Cull::Front : Cull::Back;
        } else if (k == "blend") {
            m.blend = v == "alpha" ? Blend::Alpha : v == "add" ? Blend::Add : Blend::Off;
        } else if (k == "depth_write") {
            m.depthWrite = v == "true" || v == "1" || v == "yes";
            sawDepthWrite = true;
        } else if (k == "depth_test") {
            m.depthTest = v == "true" || v == "1" || v == "yes";
        } else if (k == "shadow") {
            m.castShadow = v == "true" || v == "1" || v == "yes";
        } else if (k == "wireframe") {
            m.wireframe = v == "true" || v == "1" || v == "yes";
        } else if (k == "color") {
            float f[4] = {1, 1, 1, 1};
            const int n = parseFloats(kv.second, f, 4);
            if (n < 3) LOG_WARN("Material %s: color braucht 3-4 Zahlen", m.name.c_str());
            else m.color = glm::vec4(f[0], f[1], f[2], n == 4 ? f[3] : 1.0f);
        } else if (k == "metallic") {
            m.metallic = static_cast<float>(std::atof(kv.second.c_str()));
        } else if (k == "roughness") {
            m.roughness = static_cast<float>(std::atof(kv.second.c_str()));
        } else if (k == "emissive") {
            float f[3] = {0, 0, 0};
            if (parseFloats(kv.second, f, 3) == 3) m.emissive = glm::vec3(f[0], f[1], f[2]);
        } else if (k == "normal_scale") {
            m.normalScale = static_cast<float>(std::atof(kv.second.c_str()));
        } else {
            LOG_WARN("Material %s: unbekannter Schluessel '%s'", m.name.c_str(), k.c_str());
        }
    }
    if (!sawDepthWrite && m.blend != Blend::Off) m.depthWrite = false;  // Transparentes schreibt normalerweise keine Tiefe
    if (m.shader.empty()) {
        error = "shader ist leer";
        return false;
    }

    if (const Config::Section* t = cfg.find("textures"))
        for (const auto& kv : t->entries) m.textures.push_back({kv.first, kv.second});

    if (const Config::Section* p = cfg.find("params"))
        for (const auto& kv : p->entries) {
            float f[4] = {0, 0, 0, 0};
            const int n = parseFloats(kv.second, f, 4);
            if (n == 0) {
                LOG_WARN("Material %s: Parameter '%s' ist keine Zahl", m.name.c_str(), kv.first.c_str());
                continue;
            }
            m.params.push_back({kv.first, glm::vec4(f[0], f[1], f[2], f[3]), n});
        }

    out = std::move(m);
    return true;
}
