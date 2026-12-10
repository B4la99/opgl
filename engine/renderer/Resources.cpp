#include "renderer/Resources.h"

#include "core/Log.h"

namespace {

std::unique_ptr<Texture> makeChecker() {
    // 8x8 Magenta/Schwarz: "hier fehlt eine Datei"
    uint8_t px[8 * 8 * 4];
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) {
            const bool on = ((x / 4) + (y / 4)) % 2 == 0;
            uint8_t* p = px + (y * 8 + x) * 4;
            p[0] = on ? 255 : 20;
            p[1] = on ? 0 : 20;
            p[2] = on ? 255 : 20;
            p[3] = 255;
        }
    return Texture::fromPixels(8, 8, px);
}

}  // namespace

Resources::Resources(const AssetFiles& assets) : assets_(assets) {
    const uint8_t white[4] = {255, 255, 255, 255};
    white_ = Texture::fromPixels(1, 1, white);
    missing_ = makeChecker();
}

void Resources::clear() {
    textures_.clear();
    cubemaps_.clear();
    materials_.clear();
    models_.clear();
    fonts_.clear();
    particles_.clear();
    failedModels_.clear();
}

const Texture& Resources::texture(const std::string& name, bool srgb) {
    if (name.empty()) return *white_;
    const std::string key = srgb ? name + "#srgb" : name;
    auto it = textures_.find(key);
    if (it != textures_.end()) return it->second ? *it->second : *missing_;

    std::vector<uint8_t> bytes;
    std::unique_ptr<Texture> tex;
    for (const char* ext : {".png", ".jpg", ".jpeg", ".tga", ".bmp"}) {
        if (assets_.readBytes("textures/" + name + ext, bytes)) {
            tex = Texture::fromImageBytes(bytes, srgb);
            if (tex) break;
        }
    }
    if (!tex) LOG_WARN("Textur nicht gefunden oder defekt: textures/%s.png", name.c_str());
    const Texture& ref = tex ? *tex : *missing_;
    textures_[key] = std::move(tex);
    return ref;
}

const Texture* Resources::cubemap(const std::string& name) {
    auto it = cubemaps_.find(name);
    if (it != cubemaps_.end()) return it->second.get();

    std::vector<std::vector<uint8_t>> faces(6);
    static const char* suffix[6] = {"_px", "_nx", "_py", "_ny", "_pz", "_nz"};
    bool ok = true;
    for (int i = 0; i < 6 && ok; ++i) {
        ok = false;
        for (const char* ext : {".png", ".jpg", ".jpeg", ".tga", ".bmp"})
            if (assets_.readBytes("textures/" + name + suffix[i] + ext, faces[static_cast<size_t>(i)])) {
                ok = true;
                break;
            }
    }
    std::unique_ptr<Texture> tex;
    if (ok) tex = Texture::cubeFromImageBytes(faces, true);
    if (!tex) LOG_WARN("Cubemap nicht ladbar: textures/%s_px.png ... _nz.png (sechs gleich grosse Bilder)", name.c_str());
    const Texture* raw = tex.get();
    cubemaps_[name] = std::move(tex);
    return raw;
}

const Material* Resources::material(const std::string& name) {
    auto it = materials_.find(name);
    if (it != materials_.end()) return it->second.get();

    std::unique_ptr<Material> mat;
    std::string text, error;
    if (!assets_.readText("materials/" + name + ".mat", text)) {
        error = "Datei fehlt";
    } else {
        auto m = std::make_unique<Material>();
        m->name = name;
        if (Material::parse(text, *m, error)) mat = std::move(m);
    }
    if (!mat) LOG_ERROR("Material '%s': %s (materials/%s.mat)", name.c_str(), error.c_str(), name.c_str());
    const Material* raw = mat.get();
    materials_[name] = std::move(mat);
    return raw;
}

const ParticleConfig* Resources::particles(const std::string& name) {
    auto it = particles_.find(name);
    if (it != particles_.end()) return it->second.get();
    std::unique_ptr<ParticleConfig> cfg;
    std::string text, error;
    if (!assets_.readText("particles/" + name + ".part", text)) {
        error = "Datei fehlt";
    } else {
        auto c = std::make_unique<ParticleConfig>();
        c->name = name;
        if (ParticleConfig::parse(text, *c, error)) cfg = std::move(c);
    }
    if (!cfg) LOG_ERROR("Partikel '%s': %s (particles/%s.part)", name.c_str(), error.c_str(), name.c_str());
    const ParticleConfig* raw = cfg.get();
    particles_[name] = std::move(cfg);
    return raw;
}

const Font* Resources::font(const std::string& file, float pixelSize) {
    const std::string key = file + "@" + std::to_string(static_cast<int>(pixelSize * 10));
    auto it = fonts_.find(key);
    if (it != fonts_.end()) return it->second.get();
    auto f = Font::load(assets_, file, pixelSize);
    const Font* raw = f.get();
    fonts_[key] = std::move(f);
    return raw;
}

Resources::GpuModel* Resources::model(const std::string& file) {
    auto it = models_.find(file);
    if (it != models_.end()) return it->second.get();
    if (failedModels_.count(file)) return nullptr;

    auto gpu = std::make_unique<GpuModel>();
    std::string error;
    if (!loadGltfFromAssets(assets_, file, gpu->data, error)) {
        LOG_ERROR("%s", error.c_str());
        failedModels_[file] = true;
        return nullptr;
    }

    // Jedes Bild wird nur einmal hochgeladen, aber je nach Verwendung als sRGB (Farbe) oder linear (Daten).
    std::map<std::pair<int, bool>, const Texture*> uploaded;
    auto imageTexture = [&](int index, bool srgb) -> const Texture* {
        if (index < 0 || static_cast<size_t>(index) >= gpu->data.images.size()) return nullptr;
        const auto key = std::make_pair(index, srgb);
        auto f = uploaded.find(key);
        if (f != uploaded.end()) return f->second;
        const ImageData& img = gpu->data.images[static_cast<size_t>(index)];
        const Texture* result = nullptr;
        if (!img.bytes.empty()) {
            auto t = Texture::fromImageBytes(img.bytes, srgb);
            if (t) {
                result = t.get();
                gpu->ownTextures.push_back(std::move(t));
            }
        }
        uploaded[key] = result;
        return result;
    };

    for (const MeshData& m : gpu->data.meshes) {
        gpu->meshes.emplace_back(m.vertices, m.indices);
        MeshSurface s;
        s.tex[0] = imageTexture(m.image, true);
        s.tex[1] = imageTexture(m.normalImage, false);
        s.tex[2] = imageTexture(m.ormImage, false);
        s.tex[3] = imageTexture(m.emissiveImage, true);
        s.color = m.baseColor;
        s.metallic = m.metallic;
        s.roughness = m.roughness;
        s.emissive = m.emissive;
        s.doubleSided = m.doubleSided;
        s.blend = m.blend;
        gpu->surfaces.push_back(s);
    }

    LOG_INFO("Modell geladen: %s (%zu Meshes, %zu Gelenke, %zu Animationen)", file.c_str(), gpu->data.meshes.size(),
             gpu->data.joints.size(), gpu->data.clips.size());
    GpuModel* raw = gpu.get();
    models_[file] = std::move(gpu);
    return raw;
}
