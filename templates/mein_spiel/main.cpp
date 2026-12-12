// Mein Spiel: Szene aus assets/base/scenes/level.scene, Flugkamera (Tab = Maus, WASD), F1 = Konsole.
#include "Engine.h"

int main() {
    try {
        App app("Mein Spiel");
        app.watchAssets(true);  // Szene/Material speichern -> automatisch neu laden
        SceneFile level;
        level.load(app, "level");
        FlyCamera cam;
        while (app.frame()) {
            if (app.pressed("quit")) break;
            if (app.pollReload()) level.load(app, "level", false);
            cam.update(app);
            level.draw(app);

            app.ui().begin(app.input(), app.window().pixelScale());
            app.drawConsole();
            app.ui().end();
        }
    } catch (const std::exception& e) {
        LOG_ERROR("%s", e.what());
        return 1;
    }
}
