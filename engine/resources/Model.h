#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class AssetFiles;

// Modell-Daten aus glTF 2.0 (.glb / .gltf), unabhaengig von OpenGL (laeuft auch ohne Fenster).
// Unterstuetzt: Meshes (Dreiecke), Normalen, UVs, Skinning (JOINTS_0/WEIGHTS_0), Materialfarbe,
// Basisfarb-Textur (eingebettet oder als Datei), Skelett-Animationen (T/R/S, Linear/Step).

struct ModelVertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    uint8_t joints[4] = {0, 0, 0, 0};
    float weights[4] = {1.0f, 0.0f, 0.0f, 0.0f};
};
static_assert(sizeof(ModelVertex) == 52, "ModelVertex muss dicht gepackt sein");

struct MeshData {
    std::string name;
    std::vector<ModelVertex> vertices;
    std::vector<uint32_t> indices;
    glm::vec4 baseColor{1.0f};
    int image = -1;        // Basisfarb-Textur (Index in ModelData::images, -1 = keine)
    int normalImage = -1;  // Normal-Map
    int ormImage = -1;     // glTF: Metallic-Roughness (G = Roughness, B = Metallic)
    int emissiveImage = -1;
    float metallic = 0.0f;
    float roughness = 1.0f;
    glm::vec3 emissive{0.0f};
    bool doubleSided = false;
    bool blend = false;    // alphaMode BLEND
    bool skinned = false;
};

struct ImageData {
    std::string uri;              // Dateiname relativ zum Modell (leer bei eingebetteten Bildern)
    std::vector<uint8_t> bytes;   // PNG/JPG-Bytes (leer, wenn nicht gefunden)
};

struct JointInfo {
    std::string name;
    int parent = -1;              // Index im Skelett, -1 = Wurzel
    glm::vec3 translation{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 scale{1.0f};
    glm::mat4 inverseBind{1.0f};
    glm::mat4 rootParent{1.0f};   // Transformation ueber der Wurzel (Armature-Node), sonst Einheitsmatrix
};

struct AnimChannel {
    enum class Path { Translation, Rotation, Scale };
    int joint = 0;
    Path path = Path::Translation;
    bool step = false;
    std::vector<float> times;
    std::vector<glm::vec4> values;  // xyz (Translation/Scale) bzw. xyzw (Rotation)
};

struct AnimClip {
    std::string name;
    float duration = 0.0f;
    std::vector<AnimChannel> channels;
};

struct ModelData {
    std::vector<MeshData> meshes;
    std::vector<ImageData> images;
    std::vector<JointInfo> joints;
    std::vector<AnimClip> clips;

    int findClip(const std::string& name) const;
    bool skinned() const { return !joints.empty(); }
};

// Laedt direkt aus einer Datei. Bei Fehler false und `error` gefuellt.
bool loadGltf(const std::filesystem::path& path, ModelData& out, std::string& error);

// Laedt ueber die Packs (Name z.B. "models/character.glb"); externe Bilder werden aus demselben Ordner gelesen.
bool loadGltfFromAssets(const AssetFiles& assets, const std::string& name, ModelData& out, std::string& error);
