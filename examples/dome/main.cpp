// Dome: kleiner Dome-Keeper-Klon mit der Engine. Tagsueber graben (WASD, gegen die Erde laufen = bohren), Erz in die
// Kuppel tragen, Upgrades kaufen. Wenn der Timer ablaeuft, greifen Monster an: Maus zielen, linke Taste = Laser.
// Tasten stehen in config/input.ini (forward/back/left/right/primary). Start im Projektordner.
//   dome --shot bild.ppm [defend]   speichert ein Bild und beendet sich.
#include "Engine.h"

#include "Dome.h"

#include <cstring>

using namespace dome;

namespace {
struct Burst {
    std::unique_ptr<ParticleSystem> ps;
};

glm::vec3 cellColor(Cell c) {
    switch (c) {
        case Cell::Rock: return {0.45f, 0.46f, 0.52f};
        default: return {0.55f, 0.38f, 0.25f};
    }
}
}  // namespace

int main(int argc, char** argv) {
    const char* shot = (argc > 2 && !std::strcmp(argv[1], "--shot")) ? argv[2] : nullptr;
    const bool shotDefend = shot && argc > 3 && !std::strcmp(argv[3], "defend");
    try {
        App app("Dome");
        Renderer& r = app.renderer();
        r.post.enabled = true;
        r.post.vignette = 0.35f;
        r.post.bloomThreshold = 1.2f;
        r.shadowsEnabled = false;
        app.audio().music("music", 0.25f);

        Game g;
        std::vector<Burst> bursts;
        auto burst = [&](const char* name, glm::vec2 p, int n) {
            const ParticleConfig* pc = app.resources().particles(name);
            if (!pc) return;
            Burst b;
            b.ps = std::make_unique<ParticleSystem>(*pc, static_cast<unsigned>(bursts.size() + 7));
            b.ps->position = {p.x, p.y, 0.8f};
            b.ps->burst(n);
            b.ps->emitting = false;
            bursts.push_back(std::move(b));
        };

        if (shot) {  // Bild vorbereiten: ein Stueck graben (oder eine Welle spielen)
            for (int i = 0; i < 300; ++i) g.movePlayer(i < 100 ? glm::vec2(0, -1) : glm::vec2(i % 40 < 20 ? 1.0f : -0.2f, -0.3f), 0.02f);
            g.iron = 7;
            if (shotDefend) {
                g.startWave();
                g.wave = 3;
                for (int i = 0; i < 520; ++i) g.update(0.02f, {7.0f, 0.5f}, (i / 50) % 2 == 0);
                g.events.clear();
            }
        }

        glm::vec2 focus{0.0f, 0.0f};
        int frames = 0;
        unsigned seed = 1;
        while (app.frame()) {
            if (app.pressed("quit")) break;
            if (app.pressed("reload")) app.reload();
            const float dt = std::min(app.dt(), 0.05f);

            // ---- Eingabe -> Spiel ----
            glm::vec2 dir(0.0f);
            if (app.down("forward")) dir.y += 1;
            if (app.down("back")) dir.y -= 1;
            if (app.down("left")) dir.x -= 1;
            if (app.down("right")) dir.x += 1;
            if (!shot) g.movePlayer(dir, dt);

            // Zielpunkt: Maus -> Ebene z = 0
            const float sc = app.window().pixelScale();
            const float winW = static_cast<float>(app.width()) / sc, winH = static_cast<float>(app.height()) / sc;
            const float nx = app.input().mouseX() / winW * 2.0f - 1.0f, ny = 1.0f - app.input().mouseY() / winH * 2.0f;
            const float th = std::tan(glm::radians(app.camera.fov) * 0.5f);
            const glm::vec2 aim = glm::vec2(app.camera.pos) + glm::vec2(nx * th * (winW / winH), ny * th) * app.camera.pos.z;
            const bool fire = app.down("primary") && !app.ui().wantsMouse();
            if (!shot) g.update(dt, aim, fire);
            else if (!shotDefend) g.update(dt, aim, false);

            for (const Event& e : g.events) {
                switch (e.kind) {
                    case Ev::Dug: app.audio().play("step", 0.6f, 0.7f); burst("dust", e.pos, 14); break;
                    case Ev::Collect: app.audio().play("coin", 0.7f); burst("sparks", e.pos, 12); break;
                    case Ev::Deposit: app.audio().play("coin", 0.6f, 0.8f); break;
                    case Ev::Shot: app.audio().play("shot", 0.5f, 1.3f); break;
                    case Ev::Kill: app.audio().play("hit", 0.8f); burst("sparks", e.pos, 30); break;
                    case Ev::DomeHit: app.audio().play("hit", 0.5f, 0.6f); break;
                    case Ev::WaveStart: app.audio().play("shot", 0.7f, 0.5f); break;
                    case Ev::WaveEnd: app.audio().play("jump", 0.7f, 0.8f); break;
                    case Ev::Bought: app.audio().play("coin", 0.8f, 1.5f); break;
                }
            }
            g.events.clear();

            // ---- Kamera ----
            const glm::vec2 target = g.phase == Phase::Mine ? glm::vec2(g.player.x, glm::clamp(g.player.y, -kD + 9.0f, 2.0f)) : glm::vec2(0.0f, 1.5f);
            focus += (target - focus) * std::min(1.0f, dt * 5.0f);
            app.camera.pos = {focus.x, focus.y + 1.0f, 17.0f};
            app.camera.yaw = 0.0f;
            app.camera.pitch = 0.0f;
            r.env.ambient = glm::clamp(1.0f + focus.y / 9.0f, 0.3f, 1.0f);
            r.env.fogDensity = 0.0f;
            r.setLights({Light::sun({0.25f, -0.45f, -1.0f}, {1.0f, 0.95f, 0.85f}, 2.2f, false),
                         Light::point({g.player.x, g.player.y + 0.3f, 2.0f}, {1.0f, 0.75f, 0.45f}, g.player.y < 0 ? 70.0f : 0.0f, 11.0f)});

            // ---- Welt zeichnen ----
            app.box({0.0f, -kD * 0.5f, -1.0f}, {kW + 12.0f, static_cast<float>(kD), 0.5f}, "ground", {0.3f, 0.21f, 0.16f}, 0.5f);
            for (int row = 0; row < kD; ++row) {
                const float y = -static_cast<float>(row) - 0.5f;
                if (std::fabs(y - focus.y) > 13.0f) continue;
                for (int cx = 0; cx < kW; ++cx) {
                    const Cell c = g.cells[row][cx];
                    if (c == Cell::Air) continue;
                    const glm::vec2 p = Game::cellCenter(cx, row);
                    if (std::fabs(p.x - focus.x) > 22.0f) continue;
                    const bool rock = c == Cell::Rock;
                    app.box({p.x, p.y, 0.0f}, {0.97f, 0.97f, 1.0f}, rock ? "wall" : "ground", cellColor(c), 1.0f);
                    if (c == Cell::Iron) app.sphere({p.x, p.y, 0.55f}, 0.55f, "unlit", {1.6f, 0.7f, 0.25f});
                    if (c == Cell::Gold) app.sphere({p.x, p.y, 0.55f}, 0.6f, "unlit", {4.0f, 3.0f, 0.5f});
                }
            }
            app.box({-(kW * 0.5f + kShaft) * 0.5f - 0.1f, 0.08f, 0.0f}, {kW * 0.5f - kShaft, 0.16f, 1.0f}, "ground", {0.3f, 0.6f, 0.2f}, 1.0f);
            app.box({(kW * 0.5f + kShaft) * 0.5f + 0.1f, 0.08f, 0.0f}, {kW * 0.5f - kShaft, 0.16f, 1.0f}, "ground", {0.3f, 0.6f, 0.2f}, 1.0f);

            // Kuppel + Turm
            app.sphere({0.0f, 0.0f, 0.0f}, kDomeR * 2.0f, "glass");
            app.box({0.0f, 1.45f, 0.0f}, {0.5f, 0.3f, 0.5f}, "metal", {0.8f, 0.8f, 0.85f}, 1.0f);
            const glm::vec2 o = g.turret();
            app.line({o.x, o.y, 0.0f}, {o.x + g.laserDir.x * 0.9f, o.y + g.laserDir.y * 0.9f, 0.0f}, {0.6f, 0.6f, 0.65f}, 0.18f);
            if (g.laserOn) {
                const glm::vec2 e2 = o + g.laserDir * 22.0f;
                app.line({o.x, o.y, 0.1f}, {e2.x, e2.y, 0.1f}, {5.0f, 0.5f, 0.4f}, 0.16f);
                app.line({o.x, o.y, 0.12f}, {e2.x, e2.y, 0.12f}, {5.0f, 4.0f, 3.5f}, 0.05f);
            }

            // Spieler
            const float jit = g.digCx >= 0 ? std::sin(app.time() * 60.0f) * 0.03f : 0.0f;
            if (g.phase == Phase::Mine) {
                app.box({g.player.x, g.player.y, 0.1f}, {0.6f, 0.7f, 0.5f}, "", {1.0f, 0.72f, 0.15f});
                const glm::vec2 d = g.player + g.facing * 0.42f;
                app.box({d.x + jit, d.y + jit, 0.1f}, {0.3f, 0.3f, 0.3f}, "metal", {0.8f, 0.8f, 0.9f}, 1.0f);
                if (g.digCx >= 0) app.box({g.player.x, g.player.y + 0.6f, 0.4f}, {0.8f * g.digFraction() + 0.01f, 0.08f, 0.05f}, "", {1.0f, 1.0f, 1.0f});
                for (size_t i = 0; i < g.carried.size(); ++i)
                    app.sphere({g.player.x - 0.3f + 0.3f * static_cast<float>(i), g.player.y + 0.85f, 0.4f}, 0.22f, "unlit",
                               g.carried[i] == Cell::Gold ? glm::vec3(4.0f, 3.0f, 0.5f) : glm::vec3(1.6f, 0.7f, 0.25f));
            }

            // Monster
            for (const Monster& m : g.monsters) {
                const float bob = std::sin(app.time() * 9.0f + m.pos.x) * 0.08f;
                app.sphere({m.pos.x, m.pos.y + bob, 0.0f}, 0.95f, "toon", {0.55f, 0.12f, 0.65f});
                const float s = static_cast<float>(-m.side);
                app.sphere({m.pos.x + s * 0.18f, m.pos.y + 0.12f + bob, 0.38f}, 0.16f, "unlit", {5.0f, 0.4f, 0.3f});
                app.sphere({m.pos.x + s * 0.18f, m.pos.y - 0.1f + bob, 0.38f}, 0.16f, "unlit", {5.0f, 0.4f, 0.3f});
            }

            for (Burst& b : bursts) {
                b.ps->update(dt);
                r.drawParticles(*b.ps);
            }
            bursts.erase(std::remove_if(bursts.begin(), bursts.end(), [](const Burst& b) { return b.ps->finished(); }), bursts.end());

            // ---- UI ----
            Ui& ui = app.ui();
            ui.begin(app.input(), sc);
            ui.panel("Dome", 16, 16, 300);
            ui.progress(g.domeHp / g.domeMax(), "Kuppel " + std::to_string(static_cast<int>(g.domeHp)) + "/" + std::to_string(static_cast<int>(g.domeMax())));
            if (g.phase == Phase::Mine) ui.label("Welle " + std::to_string(g.wave) + " in " + std::to_string(static_cast<int>(g.timer)) + " s");
            else if (g.phase == Phase::Defend) ui.label("Welle " + std::to_string(g.wave) + ": " + std::to_string(g.monsters.size() + static_cast<size_t>(g.spawnLeft)) + " Monster");
            ui.label("Eisen " + std::to_string(g.iron) + "   Gold " + std::to_string(g.gold));
            ui.label("Traegst " + std::to_string(g.carried.size()) + "/" + std::to_string(g.capacity()) + (g.full ? "  VOLL" : ""), true);
            if (g.phase == Phase::Mine) {
                ui.separator();
                if (g.inDome()) {
                    if (ui.button("Laser +  (" + std::to_string(g.cost(Up::Laser)) + " Eisen)")) g.buy(Up::Laser);
                    if (ui.button("Kuppel +  (" + std::to_string(g.cost(Up::Dome)) + " Eisen)")) g.buy(Up::Dome);
                    if (ui.button("Bohrer +  (" + std::to_string(g.cost(Up::Drill)) + " Eisen)")) g.buy(Up::Drill);
                    if (ui.button("Rucksack +  (" + std::to_string(g.cost(Up::Capacity)) + " Gold)")) g.buy(Up::Capacity);
                } else {
                    ui.label("Zurueck in die Kuppel zum Abliefern und Kaufen", true);
                }
            } else if (g.phase == Phase::Defend) {
                ui.separator();
                ui.label("Maus zielen, linke Taste: Laser", true);
            }
            ui.endPanel();
            if (g.phase == Phase::Over) {
                ui.panel("Die Kuppel ist gefallen", winW * 0.5f - 160.0f, winH * 0.4f, 320);
                ui.label("Erreichte Welle: " + std::to_string(g.wave));
                if (ui.button("Neustart")) g.reset(++seed * 7919u);
                ui.endPanel();
            }
            ui.end();

            if (shot && ++frames == 3) {
                app.screenshot(shot);
                break;
            }
        }
    } catch (const std::exception& e) {
        LOG_ERROR("%s", e.what());
        return 1;
    }
}
