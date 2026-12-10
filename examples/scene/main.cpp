// Szene aus Datei laden: assets/base/scenes/demo.scene (Argument = anderer Name).
#include "Engine.h"

#include <cstring>

int main(int argc, char** argv) {
    const char* shot = (argc > 2 && !std::strcmp(argv[1], "--shot")) ? argv[2] : nullptr;
    if (shot) argc = 1;
    int frames = 0;
    try {
        App app("Scene");
        SceneFile scene;
        scene.load(app, argc > 1 ? argv[1] : "demo");
        FlyCamera fly;
        while (app.frame()) {
            if (app.pressed("quit")) break;
            if (app.pressed("reload")) {
                app.reload();
                scene.load(app, argc > 1 ? argv[1] : "demo");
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
