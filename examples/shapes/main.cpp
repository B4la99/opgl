// Alle Formen und Shader auf einen Blick. Formen: Shape::..., Shader: materials/*.mat.
// Transform::at(pos).yaw(a).size(s) ersetzt Matrizen. Starten im Projektordner.   shapes --shot bild.ppm
#include "Engine.h"

#include <cstring>

int main(int argc, char** argv) {
    const char* shot = (argc > 2 && !std::strcmp(argv[1], "--shot")) ? argv[2] : nullptr;
    try {
        App app("Shapes");
        app.renderer().post.enabled = true;
        app.camera.lookAt({0, 4.5f, 11}, {0, 1.2f, 0});
        FlyCamera fly;
        const Shape shapes[] = {Shape::Cube, Shape::Sphere, Shape::Cylinder, Shape::Cone, Shape::Pyramid,
                                Shape::Capsule, Shape::Torus, Shape::Triangle};
        const char* looks[] = {"", "toon", "normals", "checker", "gradient", "hologram", "wireframe", "metal"};
        int frames = 0;
        while (app.frame()) {
            if (app.pressed("quit")) break;
            if (!shot) fly.update(app);
            const float t = shot ? 0.8f : app.time();
            app.renderer().setLights({Light::sun({-0.4f, -1, -0.5f}, {1, 0.95f, 0.85f}, 3.0f, true)});
            app.box({0, -0.5f, 0}, {40, 1, 40}, "ground", glm::vec3(1), 0.5f);
            for (int row = 0; row < 2; ++row)
                for (int i = 0; i < 8; ++i) {
                    const glm::vec3 p(-7.0f + 2.0f * static_cast<float>(i), 1.1f + 2.4f * static_cast<float>(row), -1.5f * static_cast<float>(row));
                    const int look = (i + row * 3) % 8;
                    app.shape(shapes[i], Transform::at(p).yaw(t * 0.8f).pitch(0.3f).size(1.4f), looks[look], {1.0f, 0.6f, 0.25f});
                }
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
