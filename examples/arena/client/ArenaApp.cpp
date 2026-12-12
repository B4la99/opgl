#include "arena/client/ArenaApp.h"

#include "core/Log.h"
#include "core/Transform.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

using namespace arena;

namespace {

const glm::vec3 kPalette[8] = {
    {1.00f, 0.45f, 0.40f}, {0.45f, 0.70f, 1.00f}, {0.55f, 0.95f, 0.50f}, {1.00f, 0.85f, 0.35f},
    {0.85f, 0.55f, 1.00f}, {0.40f, 0.95f, 0.90f}, {1.00f, 0.65f, 0.30f}, {0.90f, 0.90f, 0.90f},
};

constexpr const char* kCharacterModel = "models/character.glb";

}  // namespace

ArenaApp::ArenaApp(const AppOptions& options) : options_(options) {}
ArenaApp::~ArenaApp() = default;

bool ArenaApp::setupNetwork() {
    const Config& match = data_.match();
    std::string err;

    if (options_.mode == AppOptions::Mode::Host) {
        const std::string mapFile = options_.map.empty() ? match.getString("match", "map", "maps/arena01.map") : options_.map;
        const ArenaMap* map = data_.map(mapFile);
        if (!map) return false;

        match_ = std::make_unique<Match>(*map, data_.params());
        const int bots = options_.bots >= 0 ? options_.bots : match.getInt("match", "bots", 3);
        for (int i = 0; i < bots; ++i) match_->addPlayer("Bot " + std::to_string(i + 1), true);

        hub_ = std::make_unique<LoopbackHub>();
        multi_.add(hub_.get());
        if (options_.listen) {
            const int port = options_.port >= 0 ? options_.port : match.getInt("match", "port", 7777);
            enetServer_ = createEnetServer(static_cast<uint16_t>(port), kMaxPlayers, err);
            if (enetServer_)
                multi_.add(enetServer_.get());
            else
                LOG_WARN("Mitspieler nicht moeglich: %s (Spiel laeuft ohne Netzwerk weiter)", err.c_str());
        }
        host_ = std::make_unique<HostSession>(multi_, *match_);
        clientTransport_ = hub_->connect();
    } else {
        const int port = options_.port >= 0 ? options_.port : match.getInt("match", "port", 7777);
        clientTransport_ = createEnetClient(options_.address, static_cast<uint16_t>(port), err);
        if (!clientTransport_) {
            LOG_ERROR("%s", err.c_str());
            return false;
        }
        LOG_INFO("Verbinde mit %s:%d ...", options_.address.c_str(), port);
    }

    const Config& cc = data_.client();
    const std::string name = !options_.name.empty() ? options_.name : cc.getString("player", "name", "Spieler");
    session_ = std::make_unique<ClientSession>(
        *clientTransport_, [this](const std::string& file) { return data_.map(file); }, data_.params(), name);
    session_->interpDelayTicks = cc.getFloat("net", "interp_delay", 5.0f);
    return true;
}

InputCmd ArenaApp::buildInput() const {
    InputCmd c;
    c.yaw = yaw_;
    c.pitch = pitch_;
    if (!window_->mouseCaptured()) return c;

    const int mx = (actions_.down(input_, "right") ? 1 : 0) - (actions_.down(input_, "left") ? 1 : 0);
    const int mz = (actions_.down(input_, "forward") ? 1 : 0) - (actions_.down(input_, "back") ? 1 : 0);
    c.moveX = static_cast<int8_t>(mx * 127);
    c.moveZ = static_cast<int8_t>(mz * 127);
    if (actions_.down(input_, "jump")) c.buttons |= BtnJump;
    if (actions_.down(input_, "dash")) c.buttons |= BtnDash;
    if (actions_.down(input_, "melee")) c.buttons |= BtnMelee;
    if (actions_.down(input_, "shoot")) c.buttons |= BtnShoot;
    return c;
}

void ArenaApp::loadActions() {
    std::string text;
    Config cfg;
    if (data_.assets().readText("config/input.ini", text)) cfg.parse(text);
    actions_.clear();
    actions_.load(cfg);
}

void ArenaApp::reloadAssets() {
    renderer_->dropQueued();  // gezeichnete Objekte zeigen auf Ressourcen, die gleich freigegeben werden
    resources_->clear();
    anims_.clear();
    lastAttack_.clear();
    loadActions();
    if (renderer_->reloadShaders())
        LOG_INFO("Assets neu geladen (F5)");
    else
        LOG_WARN("Shader-Fehler, alter Stand bleibt aktiv");
}

int ArenaApp::run() {
    std::string error;
    {
        const std::filesystem::path start = options_.startDir.empty() ? std::filesystem::current_path() : std::filesystem::path(options_.startDir);
        if (!data_.load(start, error) && !data_.load(std::filesystem::current_path(), error)) {
            LOG_ERROR("%s", error.c_str());
            return 1;
        }
    }
    LOG_INFO("Projektordner: %s", data_.root().string().c_str());
    loadActions();

    const Config& cc = data_.client();
    sensitivity_ = cc.getFloat("camera", "sensitivity", sensitivity_);
    fovDeg_ = cc.getFloat("camera", "fov", fovDeg_);
    camDistance_ = cc.getFloat("camera", "distance", camDistance_);
    camShoulder_ = cc.getFloat("camera", "shoulder", camShoulder_);
    camHeight_ = cc.getFloat("camera", "height", camHeight_);

    try {
        window_ = std::make_unique<Window>("Arena", 0, 0, cc.getBool("video", "vsync", true));
        resources_ = std::make_unique<Resources>(data_.assets());
        renderer_ = std::make_unique<Renderer>(data_.assets(), resources_.get());
        renderer_->env.sky = Environment::Sky::Color;
        renderer_->env.fogDensity = 0.006f;
        renderer_->shadowsEnabled = false;
    } catch (const std::exception& e) {
        LOG_ERROR("%s", e.what());
        return 1;
    }

    if (!setupNetwork()) return 1;
    window_->setMouseCaptured(true);

    double tickAcc = 0.0;
    double fps = 60.0;
    Uint64 previous = SDL_GetTicksNS();

    while (true) {
        const Uint64 now = SDL_GetTicksNS();
        double dt = static_cast<double>(now - previous) / 1e9;
        previous = now;
        if (dt > 0.1) dt = 0.1;
        if (dt > 0.0) fps += (1.0 / dt - fps) * 0.05;

        // ---- Eingabe
        input_.beginFrame();
        SDL_Event event;
        while (SDL_PollEvent(&event)) input_.handleEvent(event);
        if (input_.quitRequested() || actions_.pressed(input_, "quit")) break;
        if (actions_.pressed(input_, "mouse_toggle")) window_->setMouseCaptured(!window_->mouseCaptured());
        if (actions_.pressed(input_, "reload")) reloadAssets();

        if (window_->mouseCaptured()) {
            yaw_ += input_.mouseDX() * sensitivity_;
            pitch_ = std::clamp(pitch_ - input_.mouseDY() * sensitivity_, -1.3f, 0.9f);
        }

        // ---- Netzwerk und Spiel
        if (host_) host_->update(dt);
        session_->update();
        session_->advanceClock(dt);

        if (session_->joined()) {
            tickAcc += dt;
            while (tickAcc >= kDt) {
                session_->sendInput(buildInput());
                tickAcc -= kDt;
            }
        }

        // ---- Zeichnen
        int w = 0, h = 0;
        window_->pixelSize(w, h);
        if (w <= 0 || h <= 0) {
            SDL_Delay(10);
            continue;
        }

        if (session_->joined() && session_->map()) {
            hitFlash_ = std::max(0.0f, hitFlash_ - static_cast<float>(dt) * 2.0f);
            renderer_->env.skyColor = session_->map()->sky;
            renderer_->beginFrame(w, h, session_->map()->sky);
            drawWorld(static_cast<float>(tickAcc / kDt), static_cast<float>(dt));
            drawHud(w, h);
        } else {
            renderer_->env.skyColor = glm::vec3(0.08f, 0.09f, 0.12f);
            renderer_->beginFrame(w, h, glm::vec3(0.08f, 0.09f, 0.12f));
        }
        renderer_->flush();
        window_->swap();

        titleTimer_ -= dt;
        if (titleTimer_ <= 0.0) {
            titleTimer_ = 0.25;
            updateTitle();
            if (!session_->joined() && session_->failed()) LOG_ERROR("%s", session_->statusText().c_str());
        }
        (void)fps;
    }

    if (clientTransport_) clientTransport_->disconnect();
    if (clientTransport_) clientTransport_->flush();
    return 0;
}

void ArenaApp::updateTitle() {
    char buf[256];
    if (!session_->joined()) {
        std::snprintf(buf, sizeof buf, "Arena | %s", session_->statusText().c_str());
    } else {
        const PlayerState& st = session_->local();
        int top = 0;
        for (const auto& r : remotes_) top = std::max<int>(top, r.state.kills);
        const std::string mode = host_ ? "Host" : "Client";
        std::snprintf(buf, sizeof buf, "Arena [%s] | HP %d | Kills %d  Tode %d (bester Gegner: %d) | Ping %d ms | Spieler %d | Tab = Maus | F5 = Assets",
                      mode.c_str(), static_cast<int>(std::ceil(st.health)), st.kills, st.deaths, top,
                      static_cast<int>(session_->pingMs()), static_cast<int>(session_->infos().size()));
    }
    window_->setTitle(buf);
}

void ArenaApp::drawCharacter(int id, const PlayerState& st, const glm::vec3& pos, float dt) {
    const glm::vec3 tint = kPalette[static_cast<size_t>(id) % 8];
    Resources::GpuModel* model = resources_->model(kCharacterModel);
    if (!model) {  // Modell fehlt: einfache Box
        renderer_->drawBox(pos + glm::vec3(0.0f, 0.9f, 0.0f), glm::vec3(0.7f, 1.8f, 0.7f), tint, nullptr, 0.0f);
        return;
    }

    AnimPlayer& ap = anims_[id];
    ap.setModel(&model->data);

    const ModelData& md = model->data;
    const float hspeed = glm::length(glm::vec2(st.vel.x, st.vel.z));
    int want = md.findClip("idle");
    bool loop = true;
    float fade = 0.15f;
    float speed = 1.0f;
    bool restart = false;
    if (!st.alive()) {
        want = md.findClip("death");
        loop = false;
    } else if (st.attackTime > 0.0f) {
        want = md.findClip("attack");
        loop = false;
        fade = 0.05f;
        // neuer Schlag (Kombo): Animation von vorn
        float& prevAttack = lastAttack_[id];
        restart = st.attackTime > prevAttack + 0.01f;
        prevAttack = st.attackTime;
    } else if (st.motion == Motion::Air || st.motion == Motion::WallRun || st.motion == Motion::Dash) {
        want = md.findClip("jump");
    } else if (hspeed > 0.5f) {
        want = md.findClip("run");
        speed = std::clamp(hspeed / 6.5f, 0.6f, 1.6f);
    }
    if (want < 0 && !md.clips.empty()) want = 0;
    if (want >= 0) ap.play(want, loop, fade, restart);
    ap.update(dt, speed);

    constexpr float kPi = 3.14159265358979f;
    const glm::mat4 m = glm::translate(glm::mat4(1.0f), pos) *
                        glm::rotate(glm::mat4(1.0f), kPi - st.yaw, glm::vec3(0.0f, 1.0f, 0.0f));  // Modell schaut nach +z
    renderer_->drawModel(*model, m, tint, md.skinned() ? &ap.matrices() : nullptr);
}

void ArenaApp::drawWorld(float alpha, float frameDt) {
    const ArenaMap& map = *session_->map();
    const PlayerState& cur = session_->local();
    const PlayerState& prev = session_->localPrev();
    const glm::vec3 myPos = glm::mix(prev.pos, cur.pos, alpha) + session_->correction();

    // ---- Kamera (Third Person, ueber der Schulter, mit Spring Arm gegen Waende)
    const glm::vec3 fwd = forwardFromAngles(yaw_, pitch_);
    const glm::vec3 right = flatRight(yaw_);
    const glm::vec3 target = myPos + glm::vec3(0.0f, camHeight_, 0.0f) + right * camShoulder_;
    glm::vec3 camPos = target - fwd * camDistance_;
    {
        const glm::vec3 d = camPos - target;
        const float len = glm::length(d);
        RayHit hit;
        if (len > 0.01f && map.world.raycast(target, d / len, len, hit)) camPos = target + d / len * std::max(hit.t - 0.25f, 0.3f);
    }
    view_ = glm::lookAt(camPos, camPos + fwd, glm::vec3(0.0f, 1.0f, 0.0f));
    camPos_ = camPos;

    int w = 0, h = 0;
    window_->pixelSize(w, h);
    const glm::mat4 proj = glm::perspective(glm::radians(fovDeg_), static_cast<float>(w) / static_cast<float>(std::max(h, 1)), 0.1f, 300.0f);
    renderer_->setCamera(view_, proj, camPos);

    // ---- Karte
    for (const MapBox& b : map.boxes) {
        const Texture* tex = b.texture.empty() ? nullptr : &resources_->texture(b.texture, true);
        renderer_->drawBox(b.bounds.center(), b.bounds.max - b.bounds.min, b.color, tex, b.uvScale);
    }

    // ---- Spieler
    if (cur.health < lastHealth_ - 0.5f) hitFlash_ = 0.6f;
    lastHealth_ = cur.health;

    PlayerState me = cur;
    if (me.alive()) me.yaw = yaw_;
    drawCharacter(session_->myId(), me, myPos, frameDt);

    session_->remotes(remotes_);
    for (const auto& r : remotes_) drawCharacter(r.id, r.state, r.state.pos, frameDt);

    // ---- Leuchtspuren
    for (const ShotEvent& s : session_->takeShots()) tracers_.push_back({s.from + glm::vec3(0.0f, -0.15f, 0.0f), s.to, 0.09f});
    for (Tracer& t : tracers_) {
        renderer_->drawLine(t.from, t.to, glm::vec3(1.0f, 0.9f, 0.4f), 0.03f);
        t.life -= frameDt;
    }
    tracers_.erase(std::remove_if(tracers_.begin(), tracers_.end(), [](const Tracer& t) { return t.life <= 0.0f; }), tracers_.end());
}

void ArenaApp::drawHud(int w, int h) {
    const PlayerState& st = session_->local();
    const SimParams& sp = data_.params();
    const float W = static_cast<float>(w);
    const float H = static_cast<float>(h);

    renderer_->beginHud();

    auto bar = [&](float x, float y, float bw, float bh, float fill, const glm::vec4& color) {
        renderer_->hudRect(x - 2, y - 2, bw + 4, bh + 4, glm::vec4(0.0f, 0.0f, 0.0f, 0.55f));
        renderer_->hudRect(x, y, bw * std::clamp(fill, 0.0f, 1.0f), bh, color);
    };

    // Trefferanzeige (Schaden bekommen)
    if (hitFlash_ > 0.0f) renderer_->hudRect(0, 0, W, H, glm::vec4(0.8f, 0.0f, 0.0f, hitFlash_ * 0.4f));

    // Fadenkreuz
    const float cx = W * 0.5f, cy = H * 0.5f;
    const glm::vec4 white(1.0f, 1.0f, 1.0f, 0.9f);
    renderer_->hudRect(cx - 1, cy - 11, 2, 7, white);
    renderer_->hudRect(cx - 1, cy + 4, 2, 7, white);
    renderer_->hudRect(cx - 11, cy - 1, 7, 2, white);
    renderer_->hudRect(cx + 4, cy - 1, 7, 2, white);

    // Leben, Dash, Wandlauf
    const float hp = st.health / std::max(sp.combat.maxHealth, 1.0f);
    bar(24, H - 40, 260, 16, hp, glm::vec4(glm::mix(glm::vec3(0.9f, 0.2f, 0.15f), glm::vec3(0.3f, 0.85f, 0.35f), std::clamp(hp, 0.0f, 1.0f)), 1.0f));
    bar(24, H - 62, 160, 8, 1.0f - st.dashCooldown / std::max(sp.move.dashCooldown, 0.01f), glm::vec4(0.3f, 0.8f, 1.0f, 1.0f));
    bar(24, H - 78, 160, 6, st.wallRunLeft / std::max(sp.move.wallRunMax, 0.01f), glm::vec4(1.0f, 0.65f, 0.2f, 1.0f));

    // Tot: abdunkeln und Respawn-Balken
    if (!st.alive()) {
        renderer_->hudRect(0, 0, W, H, glm::vec4(0.25f, 0.0f, 0.0f, 0.45f));
        bar(cx - 120, cy + 60, 240, 10, 1.0f - st.respawnIn / std::max(sp.combat.respawnTime, 0.1f), glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
    }

    renderer_->endHud();
}
