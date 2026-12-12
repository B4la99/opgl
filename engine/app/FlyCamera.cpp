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
    // Gamepad: rechter Stick dreht die Kamera
    const float lookX = app.input().padAxis(SDL_GAMEPAD_AXIS_RIGHTX), lookY = app.input().padAxis(SDL_GAMEPAD_AXIS_RIGHTY);
    if (lookX != 0.0f || lookY != 0.0f) {
        c.yaw += lookX * 2.5f * app.dt();
        c.pitch = std::clamp(c.pitch - lookY * 2.5f * app.dt(), -1.55f, 1.55f);
    }
    const glm::vec3 fwd(std::sin(c.yaw), 0.0f, -std::cos(c.yaw));
    const glm::vec3 right(std::cos(c.yaw), 0.0f, std::sin(c.yaw));
    auto v = [&](const char* name) { return app.actions.value(app.input(), name); };
    glm::vec3 move = fwd * (v("forward") - v("back")) + right * (v("right") - v("left"));  // analog mit Gamepad-Stick
    move.y = v("up") - v("down");
    const float len = glm::length(move);
    if (len > 0.0f) c.pos += (move / std::max(len, 1.0f)) * c.speed * (app.down("fast") ? fastFactor : 1.0f) * app.dt();
}
