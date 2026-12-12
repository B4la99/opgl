#pragma once

#include "core/Particles.h"
#include "renderer/Font.h"
#include "renderer/GpuMesh.h"
#include "renderer/Resources.h"
#include "renderer/Scene.h"
#include "renderer/Shader.h"
#include "resources/AssetFiles.h"
#include "resources/Material.h"

#include <glm/glm.hpp>

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

struct DrawOverrides {
    glm::vec4 color{1.0f};                    // multipliziert (linear)
    glm::vec3 emissive{0.0f};                 // addiert (linear)
    const Texture* albedo = nullptr;          // ersetzt die Textur des Materials
    float uvScale = 1.0f;                     // nur fuer triplanar
    bool triplanar = false;                   // UV aus der Weltposition (Karten-Boxen)
    std::vector<Material::Param> params;      // eigene Uniforms nur fuer dieses Objekt (u_<name>), schlagen [params] des Materials

    DrawOverrides& set(const std::string& name, float v) { params.push_back({name, glm::vec4(v, 0, 0, 0), 1}); return *this; }
    DrawOverrides& set(const std::string& name, const glm::vec2& v) { params.push_back({name, glm::vec4(v, 0, 0), 2}); return *this; }
    DrawOverrides& set(const std::string& name, const glm::vec3& v) { params.push_back({name, glm::vec4(v, 0), 3}); return *this; }
    DrawOverrides& set(const std::string& name, const glm::vec4& v) { params.push_back({name, v, 4}); return *this; }
};

// Nachbearbeitung. enabled = Szene in HDR rendern, dann Bloom, Tonemapping, Vignette, FXAA.
struct PostSettings {
    bool enabled = false;
    bool bloom = true;
    float bloomThreshold = 1.0f;   // ab dieser Helligkeit (linear) leuchtet es nach
    float bloomStrength = 0.25f;
    float vignette = 0.0f;         // 0 = aus, ~0.4 = deutlich
    bool fxaa = true;
    // Eigene Vollbild-Shader (shaders/<name>.frag, .vert = `#include "fullscreen.vert"`), laufen nach Tonemapping, vor FXAA.
    // Uniforms: uTex (Bild), uTexel (1/Pixel), uTime, plus params (u_<name>).
    std::vector<std::string> passes;
    std::vector<Material::Param> params;
};

// Vorwaerts-Renderer mit Materialien, Lichtern (bis 8), einem Schatten-Licht (Directional),
// Himmel (Verlauf, Farbe oder Cubemap), PBR und Tonemapping.
//
// Ablauf pro Frame:
//   beginFrame -> setCamera -> draw*(...) beliebig oft -> flush()   (beginHud/endFrame rufen flush selbst)
// Die draw*-Aufrufe merken sich nur; gezeichnet wird in flush(): erst Schattenkarte, dann Himmel,
// dann undurchsichtige Objekte, dann transparente (hinten nach vorn).
//
// Shader und Zustand kommen aus dem Material (materials/<name>.mat). Ohne Material: "default".
class Renderer {
public:
    static constexpr int kMaxJoints = 64;
    static constexpr int kMaxLights = 8;

    // `resources` darf geteilt werden (z.B. mit App); ohne Angabe legt der Renderer eigene an.
    explicit Renderer(const AssetFiles& assets, Resources* resources = nullptr);
    ~Renderer();

    Resources& resources() { return *resources_; }

    // Shader neu aus den Packs laden. Bei Fehler bleibt der alte Stand, false + Meldung im Log.
    bool reloadShaders();
    // Verwirft alles, was in diesem Frame schon gezeichnet wurde (die Liste haelt Zeiger auf Ressourcen).
    // Muss vor Resources::clear() laufen. App::reload() macht das selbst.
    void dropQueued() {
        items_.clear();
        particleBatches_.clear();
    }

    void beginFrame(int pixelWidth, int pixelHeight, const glm::vec3& clearColor);
    void setCamera(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& cameraPos);
    void setTime(float seconds) { time_ = seconds; }  // Uniform uTime fuer eigene Shader

    // ---- Licht und Umgebung ----
    Environment env;
    void setLights(const std::vector<Light>& lights);  // ersetzt alle; leer = kein Licht ausser Umgebung
    void clearLights() { lights_.clear(); }
    int shadowMapSize = 2048;           // wirkt ab dem naechsten Frame
    float shadowDistance = 40.0f;       // so weit vor der Kamera gibt es Schatten
    float shadowBias = 0.0015f;
    bool shadowsEnabled = true;

    // ---- zeichnen ----
    using Overrides = DrawOverrides;

    // Material = nullptr: "default". Die Form ist ein Einheitswuerfel (Mitte, Groesse).
    void drawBox(const glm::vec3& center, const glm::vec3& size, const glm::vec3& color, const Texture* texture, float uvScale,
                 const Material* material = nullptr);
    // Beliebig gedrehte/skalierte Box (Einheitswuerfel * transform), sonst wie drawBox
    void drawBox(const glm::mat4& transform, const glm::vec3& color, const Texture* texture, float uvScale, const Material* material);
    void drawSphere(const glm::vec3& center, float diameter, const Material* material, const glm::vec3& color = glm::vec3(1.0f));
    // Eigenes Mesh mit eigenem Material.
    void drawMesh(const GpuMesh& mesh, const glm::mat4& transform, const Material* material, const Overrides& overrides = {},
                  const std::vector<glm::mat4>* joints = nullptr);
    // material = nullptr: Material aus der glTF-Datei. Sonst ersetzt es Shader/Zustand (Werte und Texturen der Datei bleiben).
    void drawModel(const Resources::GpuModel& model, const glm::mat4& transform, const glm::vec3& tint,
                   const std::vector<glm::mat4>* joints, const Material* material = nullptr);
    // Partikel als Billboards zur Kamera (nach setCamera aufrufen). Textur: textures/<config.texture>.png, sonst weicher Fleck.
    // Fertige Form (resources/Shapes.h) mit beliebiger Matrix/Transform. Flache Formen sind doppelseitig.
    void drawShape(Shape shape, const glm::mat4& transform, const Material* material = nullptr, const Overrides& overrides = {});
    void drawParticles(const ParticleSystem& system);
    // Rohes OpenGL an dieser Stelle der Reihenfolge (Opaque-Phase, Kamera/Licht gesetzt, Tiefentest an).
    // Du darfst Zustand aendern, solltest aber Framebuffer/Viewport lassen.
    void drawCallback(std::function<void()> fn);
    float time() const { return time_; }
    const glm::mat4& viewProj() const { return viewProj_; }
    // Zahlen des letzten gezeichneten Frames (fuer Debug-Anzeigen)
    struct Stats {
        int items = 0;   // eingereichte Zeichenaufrufe
        int culled = 0;  // davon wegen Sichtpyramide nicht gezeichnet
        int drawn = 0;
        int drawCalls = 0;   // tatsaechliche GL-Zeichenaufrufe (Haupt-Pass)
        int instanced = 0;   // Objekte, die in Instancing-Aufrufen steckten
    };
    const Stats& stats() const { return stats_; }
    bool instancing = true;      // gleiche Objekte (Mesh, Material, Overrides) in einem Aufruf zeichnen
    bool cullingEnabled = true;  // Objekte ausserhalb der Kamera weglassen (Schatten-Pass zeichnet weiter alles)
    void drawLine(const glm::vec3& from, const glm::vec3& to, const glm::vec3& color, float thickness);

    // Alles bisher Gemerkte zeichnen.
    void flush();

    // HUD in Pixeln, Ursprung links oben
    void beginHud();
    void hudRect(float x, float y, float w, float h, const glm::vec4& color);
    void endHud();
    // Zwischen beginHud/endHud: Bild/Textur und Text (Pixel, links oben). color multipliziert; uv = (u0, v0, u1, v1).
    void hudImage(const Texture& tex, float x, float y, float w, float h, const glm::vec4& color = glm::vec4(1.0f),
                  const glm::vec4& uv = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
    void hudText(const Font& font, float x, float y, const std::string& utf8, const glm::vec4& color);  // y = Oberkante der Zeile
    void hudClip(float x, float y, float w, float h);  // alles Weitere wird auf dieses Rechteck beschnitten
    void hudNoClip();
    int pixelWidth() const { return width_; }
    int pixelHeight() const { return height_; }

    // Kopie des Bildes (RGBA8, oberste Zeile zuerst). Nach flush() aufrufen, vor dem Tauschen.
    bool readPixels(std::vector<uint8_t>& rgba, int& width, int& height) const;

    PostSettings post;

    float fogDensity = -1.0f;  // alt: >= 0 ueberschreibt env.fogDensity

private:
    struct Item {
        const GpuMesh* mesh = nullptr;
        std::function<void()> callback;
        glm::mat4 model{1.0f};
        const Material* material = nullptr;
        Overrides ov;
        const Texture* tex[4] = {nullptr, nullptr, nullptr, nullptr};  // albedo, normal, orm, emissive (aus glTF)
        float metallic = -1.0f;     // < 0: aus dem Material
        float roughness = -1.0f;
        glm::vec3 emissive{0.0f};
        int cullOverride = -1;      // -1 = Material, sonst Material::Cull
        int blendOverride = -1;     // -1 = Material, sonst Material::Blend
        std::vector<glm::mat4> joints;
        float sortDistance = 0.0f;
    };

    Shader* shader(const std::string& name);
    void pushItem(Item&& item);
    void renderShadowPass();
    void renderSky();
    void drawItem(const Item& item, const glm::mat4* instances = nullptr, int instanceCount = 0);
    static bool batchable(const Item& it);
    static int batchCompare(const Item& a, const Item& b, const Material* ma, const Material* mb);
    Shader* instancedShader(const std::string& name);  // nullptr: Shader kennt kein INSTANCED
    void applyFrameUniforms(const Shader& s);
    void setupShadowTarget();
    bool ensurePostTargets();
    void runPost();
    int tonemapMode() const { return postActive_ ? 2 : (env.tonemap ? 1 : 0); }
    bool buildShadowMatrix();

    const AssetFiles& assets_;
    std::unique_ptr<Resources> ownedResources_;
    Resources* resources_ = nullptr;
    Material defaultMaterial_;
    Material unlitMaterial_;
    std::map<std::string, std::unique_ptr<Shader>> shaders_;
    std::map<std::string, bool> failedShaders_;
    std::map<std::string, std::unique_ptr<Shader>> instShaders_;
    std::set<std::string> noInstancing_;
    GLuint instanceVbo_ = 0;
    std::vector<glm::mat4> instanceScratch_;
    std::unique_ptr<Shader> hud_;
    std::unique_ptr<Shader> ui_;
    GLuint uiVao_ = 0, uiVbo_ = 0;
    std::unique_ptr<Shader> sky_;
    GpuMesh cube_;
    GpuMesh quad_;
    GpuMesh sphere_;
    std::map<Shape, std::unique_ptr<GpuMesh>> shapes_;
    GLuint emptyVao_ = 0;

    std::vector<Light> lights_;
    std::vector<Item> items_;
    struct ParticleBatch {
        std::vector<float> vertices;  // pro Ecke: pos(3) uv(2) farbe(4), 6 Ecken pro Partikel
        bool additive = true;
        const Texture* texture = nullptr;
    };
    std::vector<ParticleBatch> particleBatches_;
    GLuint particleVao_ = 0, particleVbo_ = 0;

    int width_ = 1;
    int height_ = 1;
    float time_ = 0.0f;
    unsigned frame_ = 1;
    bool pending_ = false;
    glm::mat4 view_{1.0f};
    glm::mat4 proj_{1.0f};
    glm::mat4 viewProj_{1.0f};
    Stats stats_;
    glm::vec3 camPos_{0.0f};
    glm::vec3 clearColor_{0.5f};

    // Nachbearbeitung
    bool postActive_ = false;
    int postW_ = 0, postH_ = 0;
    GLuint msFbo_ = 0, msColor_ = 0, msDepth_ = 0;
    GLuint hdrFbo_ = 0, hdrTex_ = 0;
    GLuint ldrFbo_ = 0, ldrTex_ = 0, ldr2Fbo_ = 0, ldr2Tex_ = 0;
    std::map<std::string, std::unique_ptr<Shader>> postCustom_;
    std::set<std::string> postCustomFailed_;  // einmal melden, F5 versucht erneut
    bool postBroken_ = false;                 // Post-Shader/Framebuffer kaputt: ohne Post weiterlaufen, F5 versucht erneut
    GLuint bloomFbo_[2][2] = {{0, 0}, {0, 0}}, bloomTex_[2][2] = {{0, 0}, {0, 0}};
    std::unique_ptr<Shader> postBright_, postBlur_, postComposite_, postFxaa_;
    void releasePostTargets();

    // Schatten
    GLuint shadowFbo_ = 0;
    GLuint shadowTex_ = 0;
    int shadowSize_ = 0;
    glm::mat4 lightViewProj_{1.0f};
    bool shadowActive_ = false;
    int shadowLight_ = -1;
};
