#pragma once

#include "core/Particles.h"
#include "renderer/Font.h"
#include "renderer/GpuMesh.h"
#include "renderer/Texture.h"
#include "resources/AssetFiles.h"
#include "resources/Material.h"
#include "resources/Model.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

// Laedt Texturen, Cubemaps, Materialien und Modelle aus den Packs und haelt sie im Speicher.
// Fehlende Dateien ergeben ein auffaelliges Platzhalter-Muster statt eines Absturzes.
// clear() + neu laden = "Hot Reload" (z.B. nach dem Aendern eines Skins). Zeiger auf Ressourcen
// gelten bis zum naechsten clear().
class Resources {
public:
    // Was aus der glTF-Datei pro Mesh kommt (Texturen: albedo, normal, orm, emissive; nullptr = keine)
    struct MeshSurface {
        const Texture* tex[4] = {nullptr, nullptr, nullptr, nullptr};
        glm::vec4 color{1.0f};
        float metallic = 0.0f;
        float roughness = 1.0f;
        glm::vec3 emissive{0.0f};
        bool doubleSided = false;
        bool blend = false;
    };
    struct GpuModel {
        ModelData data;
        std::vector<GpuMesh> meshes;          // parallel zu data.meshes
        std::vector<MeshSurface> surfaces;    // parallel zu data.meshes
        std::vector<std::unique_ptr<Texture>> ownTextures;
    };

    explicit Resources(const AssetFiles& assets);

    // textures/<name>.png (oder .jpg/.tga/.bmp). Immer gueltig. srgb = Farbtextur.
    const Texture& texture(const std::string& name, bool srgb = false);
    const Texture& white() const { return *white_; }

    // textures/<name>_px.png, _nx, _py, _ny, _pz, _nz. nullptr, wenn nicht vorhanden.
    const Texture* cubemap(const std::string& name);

    // materials/<name>.mat. nullptr, wenn nicht ladbar (Fehler wird einmal geloggt).
    const Material* material(const std::string& name);

    // particles/<name>.part. nullptr, wenn nicht ladbar.
    const ParticleConfig* particles(const std::string& name);

    // fonts/<datei>.ttf in einer Groesse. nullptr, wenn nicht ladbar.
    const Font* font(const std::string& file, float pixelSize);

    // z.B. "models/character.glb". nullptr, wenn nicht ladbar (Fehler wird geloggt, nur einmal).
    GpuModel* model(const std::string& file);

    void clear();

private:
    const AssetFiles& assets_;
    std::unique_ptr<Texture> white_;
    std::unique_ptr<Texture> missing_;
    std::map<std::string, std::unique_ptr<Texture>> textures_;
    std::map<std::string, std::unique_ptr<Texture>> cubemaps_;
    std::map<std::string, std::unique_ptr<Material>> materials_;
    std::map<std::string, std::unique_ptr<GpuModel>> models_;
    std::map<std::string, std::unique_ptr<Font>> fonts_;
    std::map<std::string, std::unique_ptr<ParticleConfig>> particles_;
    std::map<std::string, bool> failedModels_;
};
