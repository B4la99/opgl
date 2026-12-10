#include "app/FlyCamera.h"

#include <algorithm>
#include <cmath>

void FlyCamera::update(App& app) {
    Camera& c = app.camera;
    if (app.pressed("mouse_toggle")) {
        captured = !captured;
        app.window().setMouseCaptured(captured);
    }
    if (captured) {
        c.yaw += app.input().mouseDX() * mouseSensitivity;
        c.pitch = std::clamp(c.pitch - app.input().mouseDY() * mouseSensitivity, -1.55f, 1.55f);
    }
    const glm::vec3 fwd(std::sin(c.yaw), 0.0f, -std::cos(c.yaw));
    const glm::vec3 right(std::cos(c.yaw), 0.0f, std::sin(c.yaw));
    glm::vec3 move(0.0f);
    if (app.down("forward")) move += fwd;
    if (app.down("back")) move -= fwd;
    if (app.down("right")) move += right;
    if (app.down("left")) move -= right;
    if (app.down("up")) move.y += 1.0f;
    if (app.down("down")) move.y -= 1.0f;
    if (glm::length(move) > 0.0f) c.pos += glm::normalize(move) * c.speed * (app.down("fast") ? fastFactor : 1.0f) * app.dt();
}
