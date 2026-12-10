// Leinwand: Boden, Kisten, laufender Charakter. Tasten stehen in assets/base/config/input.ini,
// nicht im Code. Starten im Projektordner.

#include "Engine.h"

int main() {
    try {
        App app("Hello Engine");
        FlyCamera fly;  // optional, kann ersetzt werden
        while (app.frame()) {
            if (app.pressed("quit")) break;
            if (app.pressed("reload")) app.reload();
            fly.update(app);

            app.box({0, -0.5f, 0}, {40, 1, 40}, "ground", glm::vec3(1), 0.5f);
            app.box({3, 0.75f, 0}, {1.5f, 1.5f, 1.5f}, "crate");
            app.box({-3, 0.75f, 1}, {1.5f, 1.5f, 1.5f}, "metal");
            app.model("models/character.glb", {0, 0, 0}, app.time(), "run");

            app.renderer().beginHud();  // GUI gehoert dir: hier nur ein Balken
            app.renderer().hudRect(10, 10, 200, 20, {0, 0, 0, 0.5f});
            app.renderer().endHud();
        }
    } catch (const std::exception& e) {
        LOG_ERROR("%s", e.what());
        return 1;
    }
}
