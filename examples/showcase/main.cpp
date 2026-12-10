// Zeigt die Moeglichkeiten des Renderers: Materialien, eigener Shader (toon), Licht, Schatten, Himmel.
// Starten im Projektordner.  showcase --shot bild.ppm  speichert ein Bild und beendet sich.

#include "Engine.h"

#include <cmath>
#include <cstring>

int main(int argc, char** argv) {
    const char* shot = (argc > 2 && !std::strcmp(argv[1], "--shot")) ? argv[2] : nullptr;
    try {
        AppOptions opt;
        opt.title = "Showcase";
        if (shot) {
            opt.width = 960;
            opt.height = 540;
        }
        App app(opt);
        FlyCamera fly;
        app.camera.pos = {0, 3.2f, 9};
        app.camera.pitch = -0.25f;

        Renderer& r = app.renderer();
        float gray = 0.0f;
        r.post.enabled = true;       // HDR + Bloom + FXAA
        r.post.vignette = 0.25f;
        r.setLights({
            Light::sun({-0.5f, -0.9f, -0.35f}, {1.0f, 0.95f, 0.85f}, 3.5f, true),  // Sonne mit Schatten
            Light::point({-3, 2.2f, 2}, {1.0f, 0.4f, 0.2f}, 25.0f, 12.0f),         // oranges Punktlicht
            Light::spot({4, 5, 3}, {-0.5f, -1, -0.4f}, {0.4f, 0.6f, 1.0f}, 60.0f, 20.0f, 12.0f, 24.0f),
        });

        app.audio().music("music", 0.3f);
        ParticleSystem fire(*app.resources().particles("fire"), 1);
        fire.position = {-5, 0.2f, 3};
        ParticleSystem smoke(*app.resources().particles("smoke"), 2);
        smoke.position = {-5, 1.0f, 3};
        ParticleSystem sparks(*app.resources().particles("sparks"), 3);
        sparks.position = {0, 2.2f, -4};
        if (shot)  // fuer das Bild schon "eingeschwungen"
            for (int i = 0; i < 90; ++i) { fire.update(1 / 60.0f); smoke.update(1 / 60.0f); }
        int frames = 0;
        while (app.frame()) {
            if (app.pressed("quit")) break;
            if (app.pressed("reload")) app.reload();
            if (!shot) fly.update(app);
            if (app.pressed("primary") && !app.ui().wantsMouse()) app.audio().play3d("shot", {0, 1, -4});  // Klick: Schuss aus der Kiste

            const float t = shot ? 0.8f : app.time();
            app.box({0, -0.5f, 0}, {60, 1, 60}, "ground", glm::vec3(1), 0.4f);
            app.box({0, 1.0f, -4}, {2, 2, 2}, "", glm::vec3(1), 1.0f, "crate");
            app.box({-5, 0.75f, -2}, {1.5f, 1.5f, 1.5f}, "metal");
            app.sphere({-2.5f, 0.8f, 1.5f}, 1.6f, "metal");
            app.sphere({0, 0.8f + std::fabs(std::sin(t * 2)) * 0.8f, 1.5f}, 1.6f, "default", {0.9f, 0.2f, 0.2f});
            app.sphere({2.5f, 0.8f, 1.5f}, 1.6f, "toon");
            app.box({5, 1.0f, -2}, {0.2f, 2, 2.5f}, "", glm::vec3(1), 1.0f, "glass");
            app.model("models/character.glb", {-1.5f, 0, -1.5f}, t, "run");
            app.model("models/character.glb", {1.5f, 0, -1.5f}, -t, "idle", 1.0f, 1, "toon");

            fire.update(app.dt());
            smoke.update(app.dt());
            sparks.update(app.dt());
            if (app.pressed("primary") && !app.ui().wantsMouse()) sparks.burst(40);
            if (shot && frames == 0) sparks.burst(40);
            app.renderer().drawParticles(smoke);
            app.renderer().drawParticles(fire);
            app.renderer().drawParticles(sparks);

            // UI: Panel mit Reglern, die direkt auf den Renderer wirken
            static float exposure = 1.0f;
            static bool shadows = true;
            static std::string name = "Bela";
            app.ui().begin(app.input(), app.window().pixelScale());
            app.ui().panel("Einstellungen", 16, 16, 280);
            app.ui().label("Showcase: Materialien, Licht, UI");
            app.ui().separator();
            app.ui().slider("Belichtung", exposure, 0.2f, 3.0f);
            app.ui().checkbox("Schatten", shadows);
            app.ui().checkbox("Bloom", r.post.bloom);
            if (app.ui().slider("Grau", gray, 0.0f, 1.0f)) {  // eigener Post-Pass: shaders/post_grayscale.frag
                r.post.passes = gray > 0.0f ? std::vector<std::string>{"post_grayscale"} : std::vector<std::string>{};
                r.post.params = {{"amount", glm::vec4(gray, 0, 0, 0), 1}};
            }
            app.ui().textField("Name", name);
            app.ui().progress(0.65f, "Laden 65%");
            if (app.ui().button("Neu laden")) app.reload();
            app.ui().endPanel();
            app.ui().end();
            r.env.exposure = exposure;
            r.shadowsEnabled = shadows;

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
