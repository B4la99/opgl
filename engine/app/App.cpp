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
#ifdef ENGINE_ASSETS_DIR
    {   // Engine-Assets zuerst (niedrigste Prioritaet), das Spiel darueber - ausser Spiel und Engine sind derselbe Ordner
        std::error_code ec;
        const fs::path engineBase = ENGINE_ASSETS_DIR;
        if (fs::is_directory(engineBase, ec) && fs::weakly_canonical(engineBase, ec) != fs::weakly_canonical(root / "assets" / "base", ec))
            assets_.mount(engineBase);
    }
#endif
    assets_.mount(root / "assets" / "base");
    assets_.mountPacks(root / "packs");

    baseTitle_ = o.title;
    window_ = std::make_unique<Window>(o.title, o.width, o.height, o.vsync);
    resources_ = std::make_unique<Resources>(assets_);
    renderer_ = std::make_unique<Renderer>(assets_, resources_.get());
    ui_ = std::make_unique<Ui>(*renderer_, *resources_, assets_);
    audio_ = std::make_unique<Audio>(assets_);
    window_->setTextInput(true);
    loadActions();
    // Standard-Variablen und -Befehle der Konsole
    console_.variable("instancing", &renderer_->instancing, "instancing an/aus");
    console_.variable("culling", &renderer_->cullingEnabled, "Sichtpyramiden-Culling an/aus");
    console_.variable("shadows", &renderer_->shadowsEnabled, "Schatten an/aus");
    console_.variable("post", &renderer_->post.enabled, "Nachbearbeitung an/aus");
    console_.variable("bloom", &renderer_->post.bloom, "Bloom an/aus");
    console_.variable("bloom_strength", &renderer_->post.bloomStrength);
    console_.variable("vignette", &renderer_->post.vignette);
    console_.variable("fxaa", &renderer_->post.fxaa);
    console_.variable("exposure", &renderer_->env.exposure);
    console_.variable("fog", &renderer_->env.fogDensity);
    console_.variable("fov", &camera.fov, "Sichtfeld in Grad");
    console_.variable("speed", &camera.speed, "Flugkamera-Tempo");
    console_.variable("debug_title", &debugTitle, "FPS/Stats im Fenstertitel");
    console_.command("reload", "reload  Ressourcen neu laden", [this](const std::vector<std::string>&) {
        reload();
        return std::string("neu geladen");
    });
    console_.command("stats", "stats  Zeichenstatistik", [this](const std::vector<std::string>&) {
        const Renderer::Stats& st = renderer_->stats();
        return std::to_string(st.drawn) + " Objekte, " + std::to_string(st.drawCalls) + " Aufrufe (" + std::to_string(st.instanced) +
               " instanziert), " + std::to_string(st.culled) + " weggeschnitten";
    });
    console_.command("screenshot", "screenshot <datei.ppm>", [this](const std::vector<std::string>& a) {
        if (a.empty()) return std::string("Dateiname fehlt");
        screenshot(a[0]);
        return "gespeichert: " + a[0];
    });
    console_.command("quit", "quit  Programm beenden", [this](const std::vector<std::string>&) {
        quitRequested_ = true;
        return std::string("bis bald");
    });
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

void App::drawConsole(float width) {
    if (pressed("console")) {
        console_.open = !console_.open;
        if (console_.open) ui_->focusTextField("console_input");
    }
    if (!console_.open) return;
    Ui& ui = *ui_;
    ui.panel("Konsole  (F1 schliesst, help = Befehle)", 8, 8, width);
    const std::vector<std::string>& lines = console_.lines();
    const size_t first = lines.size() > 10 ? lines.size() - 10 : 0;
    for (size_t i = first; i < lines.size(); ++i) ui.label(lines[i], lines[i].rfind("> ", 0) != 0);
    if (ui.wantsKeyboard()) {
        if (input_.pressed(SDL_SCANCODE_UP)) console_.historyStep(-1);
        if (input_.pressed(SDL_SCANCODE_DOWN)) console_.historyStep(1);
    }
    if (ui.textField("console_input", console_.input)) {
        const std::string line = console_.input;
        console_.input.clear();
        console_.execute(line);
        ui.focusTextField("console_input");  // nach Enter weitertippen
    }
    ui.endPanel();
}

void App::watchAssets(bool on) {
    watching_ = on;
    watcher_.clear();
    if (!on) return;
    for (const auto& r : assets_.roots()) watcher_.add(r);
    watcher_.poll();  // Grundzustand
}

bool App::pollReload() {
    if (!watching_ || time_ < nextPoll_) return false;
    nextPoll_ = time_ + 0.4;
    if (!watcher_.poll()) return false;
    LOG_INFO("Assets geaendert - lade neu");
    reload();
    return true;
}

void App::debugBox(const glm::vec3& mn, const glm::vec3& mx, const glm::vec3& color) {
    debugBox(glm::translate(glm::mat4(1.0f), (mn + mx) * 0.5f) * glm::scale(glm::mat4(1.0f), mx - mn), color);
}

void App::debugBox(const glm::mat4& t, const glm::vec3& color) {
    glm::vec3 c[8];
    for (int i = 0; i < 8; ++i) c[i] = glm::vec3(t * glm::vec4((i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f, 1.0f));
    for (int i = 0; i < 8; ++i)
        for (int bit = 1; bit <= 4; bit <<= 1)
            if (!(i & bit)) renderer_->drawLine(c[i], c[i | bit], color, 0.03f);
}

void App::debugAxes(const glm::mat4& t, float length) {
    const glm::vec3 o(t[3]);
    renderer_->drawLine(o, o + glm::vec3(t[0]) * length, {1, 0.2f, 0.2f}, 0.05f);
    renderer_->drawLine(o, o + glm::vec3(t[1]) * length, {0.3f, 1, 0.3f}, 0.05f);
    renderer_->drawLine(o, o + glm::vec3(t[2]) * length, {0.3f, 0.5f, 1}, 0.05f);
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
    if (input_.quitRequested() || quitRequested_) return false;

    const double now = static_cast<double>(SDL_GetTicksNS()) * 1e-9;
    dt_ = static_cast<float>(std::min(now - lastTicks_, 0.1));
    lastTicks_ = now;
    time_ += static_cast<double>(dt_);

    window_->pixelSize(w_, h_);
    if (debugTitle && time_ >= nextTitle_) {
        nextTitle_ = time_ + 0.5;
        if (baseTitle_.empty()) baseTitle_ = "Engine";
        const Renderer::Stats& st = renderer_->stats();
        char buf[200];
        std::snprintf(buf, sizeof buf, " | %.0f FPS  %.1f ms | %d Objekte, %d Aufrufe (%d instanziert), %d weggeschnitten", dt_ > 0 ? 1.0f / dt_ : 0.0f, dt_ * 1000.0f, st.drawn, st.drawCalls, st.instanced, st.culled);
        window_->setTitle(baseTitle_ + buf);
    }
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
            a.player->play(clipIndex, a.loop, a.fade);
            a.clip = clip;
        }
        a.player->update(dt_, a.speed);
        joints = &a.player->matrices();
    }
    renderer_->drawModel(*m, t, glm::vec3(1.0f), joints, material.empty() ? nullptr : resources_->material(material));
}

void App::animStyle(const std::string& file, int id, bool loop, float speed, float fadeSeconds) {
    Anim& a = anims_[file + "#" + std::to_string(id)];
    a.loop = loop;
    a.speed = speed;
    a.fade = fadeSeconds;
}

bool App::animFinished(const std::string& file, int id) const {
    const auto it = anims_.find(file + "#" + std::to_string(id));
    return it != anims_.end() && it->second.player && it->second.player->finished();
}

void App::line(const glm::vec3& a, const glm::vec3& b, const glm::vec3& color, float thickness) {
    renderer_->drawLine(a, b, color, thickness);
}
