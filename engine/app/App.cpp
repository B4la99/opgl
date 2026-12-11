#include "app/App.h"

#include "core/Config.h"
#include "core/Log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <filesystem>
#include <stdexcept>

void Camera::lookAt(const glm::vec3& eye, const glm::vec3& target) {
    pos = eye;
    const glm::vec3 d = glm::normalize(target - eye);
    yaw = std::atan2(d.x, -d.z);
    pitch = std::asin(std::clamp(d.y, -1.0f, 1.0f));
}

App::App(const AppOptions& o) {
    namespace fs = std::filesystem;
    fs::path root = o.root;
    if (root.empty() && !AssetFiles::findProjectRoot(fs::current_path(), root))
        throw std::runtime_error("Ordner assets/base nicht gefunden (Programm im Projektordner starten)");
    assets_.mount(root / "assets" / "base");
    assets_.mountPacks(root / "packs");

    window_ = std::make_unique<Window>(o.title, o.width, o.height, o.vsync);
    resources_ = std::make_unique<Resources>(assets_);
    renderer_ = std::make_unique<Renderer>(assets_, resources_.get());
    ui_ = std::make_unique<Ui>(*renderer_, *resources_, assets_);
    audio_ = std::make_unique<Audio>(assets_);
    window_->setTextInput(true);
    loadActions();
    lastTicks_ = static_cast<double>(SDL_GetTicksNS()) * 1e-9;
}

App::~App() = default;

void App::loadActions() {
    std::string text;
    Config cfg;
    if (assets_.readText("config/input.ini", text)) cfg.parse(text);
    actions.clear();
    actions.load(cfg);
}

void App::screenshot(const std::string& path) {
    renderer_->flush();
    std::vector<uint8_t> px;
    int w = 0, h = 0;
    renderer_->readPixels(px, w, h);
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);  // PPM, mit jedem Bildprogramm oeffenbar/konvertierbar
    for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f);
    std::fclose(f);
}

void App::reload() {
    renderer_->dropQueued();  // schon gezeichnete Objekte zeigen auf Ressourcen, die gleich freigegeben werden
    resources_->clear();
    anims_.clear();
    audio_->clear();
    renderer_->reloadShaders();
    ui_->loadTheme();
    loadActions();
}

bool App::frame() {
    if (inFrame_) {
        renderer_->flush();
        window_->swap();
    }
    inFrame_ = true;

    input_.beginFrame();
    SDL_Event e;
    while (SDL_PollEvent(&e)) input_.handleEvent(e);
    if (input_.quitRequested()) return false;

    const double now = static_cast<double>(SDL_GetTicksNS()) * 1e-9;
    dt_ = static_cast<float>(std::min(now - lastTicks_, 0.1));
    lastTicks_ = now;
    time_ += static_cast<double>(dt_);

    window_->pixelSize(w_, h_);
    renderer_->setTime(static_cast<float>(time_));
    renderer_->beginFrame(w_, h_, sky);
    const glm::vec3 look(std::cos(camera.pitch) * std::sin(camera.yaw), std::sin(camera.pitch),
                         -std::cos(camera.pitch) * std::cos(camera.yaw));
    renderer_->setCamera(view(), projection(), camera.pos);
    audio_->setListener(camera.pos, look, glm::vec3(0, 1, 0));
    return true;
}

Mat4 App::view() const {
    const glm::vec3 look(std::cos(camera.pitch) * std::sin(camera.yaw), std::sin(camera.pitch),
                         -std::cos(camera.pitch) * std::cos(camera.yaw));
    return math::lookAt(camera.pos, camera.pos + look);
}

Mat4 App::projection() const { return math::perspective(camera.fov, static_cast<float>(w_) / static_cast<float>(std::max(h_, 1)), 0.1f, 500.0f); }

math::Ray App::mouseRay() const {
    const float s = window_->pixelScale();  // Maus in Fenster-Einheiten, Bild in Pixeln
    return math::screenRay(input_.mouseX() * s, input_.mouseY() * s, static_cast<float>(w_), static_cast<float>(h_), view(), projection());
}

void App::box(const glm::vec3& center, const glm::vec3& size, const std::string& texture, const glm::vec3& color, float uvScale,
              const std::string& material) {
    const Texture* tex = texture.empty() ? nullptr : &resources_->texture(texture, true);
    renderer_->drawBox(center, size, color, tex, uvScale, material.empty() ? nullptr : resources_->material(material));
}

void App::box(const glm::mat4& transform, const std::string& texture, const glm::vec3& color, float uvScale, const std::string& material) {
    const Texture* tex = texture.empty() ? nullptr : &resources_->texture(texture, true);
    renderer_->drawBox(transform, color, tex, uvScale, material.empty() ? nullptr : resources_->material(material));
}

void App::shape(Shape s, const glm::mat4& transform, const std::string& material, const glm::vec3& color, const std::string& texture) {
    DrawOverrides ov;
    ov.color = glm::vec4(glm::pow(color, glm::vec3(2.2f)), 1.0f);
    if (!texture.empty()) ov.albedo = &resources_->texture(texture, true);
    renderer_->drawShape(s, transform, material.empty() ? nullptr : resources_->material(material), ov);
}

void App::sphere(const glm::vec3& center, float diameter, const std::string& material, const glm::vec3& color) {
    renderer_->drawSphere(center, diameter, material.empty() ? nullptr : resources_->material(material), color);
}

void App::model(const std::string& file, const glm::vec3& pos, float yaw, const std::string& clip, float scale, int id,
                const std::string& material) {
    glm::mat4 t = glm::translate(glm::mat4(1.0f), pos);
    t = glm::rotate(t, yaw, glm::vec3(0, 1, 0));
    t = glm::scale(t, glm::vec3(scale));
    model(file, t, clip, id, material);
}

void App::model(const std::string& file, const glm::mat4& t, const std::string& clip, int id, const std::string& material) {
    Resources::GpuModel* m = resources_->model(file);
    if (!m) return;
    const std::vector<glm::mat4>* joints = nullptr;
    const int clipIndex = clip.empty() ? -1 : m->data.findClip(clip);
    if (clipIndex >= 0 && m->data.skinned()) {
        Anim& a = anims_[file + "#" + std::to_string(id)];
        if (!a.player) a.player = std::make_unique<AnimPlayer>(&m->data);
        if (a.clip != clip) {
            a.player->play(clipIndex, true);
            a.clip = clip;
        }
        a.player->update(dt_);
        joints = &a.player->matrices();
    }
    renderer_->drawModel(*m, t, glm::vec3(1.0f), joints, material.empty() ? nullptr : resources_->material(material));
}

void App::line(const glm::vec3& a, const glm::vec3& b, const glm::vec3& color, float thickness) {
    renderer_->drawLine(a, b, color, thickness);
}
