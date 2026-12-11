// Szene aus Datei laden: assets/base/scenes/demo.scene (Argument = anderer Name, z.B. "stadt").
//   scene [name]            scene --shot datei.ppm [name]
#include "Engine.h"

#include <cstring>

int main(int argc, char** argv) {
    const char* shot = (argc > 2 && !std::strcmp(argv[1], "--shot")) ? argv[2] : nullptr;
    const char* name = shot ? (argc > 3 ? argv[3] : "demo") : (argc > 1 ? argv[1] : "demo");
    int frames = 0;
    try {
        App app("Scene");
        SceneFile scene;
        scene.load(app, name);
        FlyCamera fly;
        if (!shot) app.watchAssets(true);  // Datei speichern -> Szene, Shader, Materialien laden sich selbst neu
        while (app.frame()) {
            if (app.pressed("quit")) break;
            if (app.pollReload()) scene.load(app, name, false);
            if (app.pressed("reload")) {
                app.reload();
                scene.load(app, name);
            }
            fly.update(app);
            scene.draw(app);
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
