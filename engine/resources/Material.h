#pragma once
// Material aus einer Textdatei (materials/<name>.mat), ohne OpenGL. Das Material bestimmt:
// welcher Shader (shaders/<shader>.vert/.frag), Render-Zustand, Standardwerte und eigene Parameter.
//
//   [material]
//   shader = pbr               ; beliebiger Shadername aus shaders/
//   cull = back                ; back | front | none
//   blend = off                ; off | alpha | add
//   depth_write = true
//   depth_test = true
//   shadow = true              ; wirft Schatten
//   color = 1, 1, 1, 1         ; sRGB, wird mit Textur und Objektfarbe multipliziert
//   metallic = 0.0
//   roughness = 0.8
//   emissive = 0, 0, 0
//   normal_scale = 1
//
//   [textures]                 ; Name aus textures/<name>.png
//   albedo = crate             ; Standard-Slots: albedo, normal, orm (G=Rauheit, B=Metall), emissive
//   noise = rauschen           ; jeder andere Name wird ein Sampler  u_noise  (Einheiten 4..)
//
//   [params]                   ; eigene Uniforms: wobble = 2.5  ->  uniform float u_wobble
//   wobble = 2.5               ; 1-4 Zahlen: float / vec2 / vec3 / vec4

#include <glm/glm.hpp>

#include <string>
#include <vector>

struct Material {
    enum class Cull { Back, Front, None };
    enum class Blend { Off, Alpha, Add };

    struct Param {
        std::string name;  // ohne "u_"
        glm::vec4 value{0.0f};
        int components = 1;
    };
    struct TextureSlot {
        std::string slot;     // "albedo", "normal", "orm", "emissive" oder eigener Name
        std::string texture;  // Dateiname ohne Ordner/Endung
    };

    std::string name;
    std::string shader = "pbr";
    Cull cull = Cull::Back;
    Blend blend = Blend::Off;
    bool depthWrite = true;
    bool depthTest = true;
    bool castShadow = true;
    bool wireframe = false;

    glm::vec4 color{1.0f};  // sRGB
    float metallic = 0.0f;
    float roughness = 0.8f;
    glm::vec3 emissive{0.0f};
    float normalScale = 1.0f;

    std::vector<TextureSlot> textures;
    std::vector<Param> params;

    const TextureSlot* findTexture(const std::string& slot) const;

    // false + Meldung bei unbrauchbarem Inhalt; unbekannte Schluessel werden nur gewarnt (im Log).
    static bool parse(const std::string& text, Material& out, std::string& error);
};
