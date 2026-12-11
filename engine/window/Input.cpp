#include "window/Input.h"

void Input::beginFrame() {
    pressed_.fill(false);
    mousePressed_.fill(false);
    mouseReleased_.fill(false);
    padPressed_.fill(false);
    typed_.clear();
    mouseDX_ = 0.0f;
    mouseDY_ = 0.0f;
    wheel_ = 0.0f;
}

void Input::handleEvent(const SDL_Event& e) {
    switch (e.type) {
        case SDL_EVENT_QUIT:
            quit_ = true;
            break;
        case SDL_EVENT_KEY_DOWN:
            if (valid(e.key.scancode)) {
                if (!e.key.repeat) pressed_[e.key.scancode] = true;
                down_[e.key.scancode] = true;
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (valid(e.key.scancode)) down_[e.key.scancode] = false;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button < mouse_.size()) {
                mouse_[e.button.button] = true;
                mousePressed_[e.button.button] = true;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (e.button.button < mouse_.size()) {
                mouse_[e.button.button] = false;
                mouseReleased_[e.button.button] = true;
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            mouseX_ = e.motion.x;
            mouseY_ = e.motion.y;
            mouseDX_ += e.motion.xrel;
            mouseDY_ += e.motion.yrel;
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            wheel_ += e.wheel.y;
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (e.text.text) typed_ += e.text.text;
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (!pad_) pad_ = SDL_OpenGamepad(e.gdevice.which);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (pad_ && SDL_GetGamepadID(pad_) == e.gdevice.which) {
                SDL_CloseGamepad(pad_);
                pad_ = nullptr;
                padDown_.fill(false);
                padAxis_.fill(0.0f);
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (e.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT) {
                padDown_[e.gbutton.button] = true;
                padPressed_[e.gbutton.button] = true;
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (e.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT) padDown_[e.gbutton.button] = false;
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (e.gaxis.axis < SDL_GAMEPAD_AXIS_COUNT) padAxis_[e.gaxis.axis] = static_cast<float>(e.gaxis.value) / 32767.0f;
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            down_.fill(false);  // sonst "klemmen" Tasten beim Alt-Tab
            mouse_.fill(false);
            break;
        default:
            break;
    }
}

bool Input::down(SDL_Scancode key) const {
    return valid(key) && down_[key];
}

bool Input::pressed(SDL_Scancode key) const {
    return valid(key) && pressed_[key];
}

bool Input::mouseDown(int button) const {
    return button >= 0 && static_cast<size_t>(button) < mouse_.size() && mouse_[static_cast<size_t>(button)];
}

bool Input::mousePressed(int button) const {
    return button >= 0 && static_cast<size_t>(button) < mousePressed_.size() && mousePressed_[static_cast<size_t>(button)];
}

bool Input::mouseReleased(int button) const {
    return button >= 0 && static_cast<size_t>(button) < mouseReleased_.size() && mouseReleased_[static_cast<size_t>(button)];
}

float Input::padAxis(SDL_GamepadAxis a) const {
    if (a < 0 || a >= SDL_GAMEPAD_AXIS_COUNT) return 0.0f;
    float v = padAxis_[a];
    if (v < -1.0f) v = -1.0f;
    const float m = v < 0 ? -v : v;
    if (m <= padDeadzone) return 0.0f;
    const float scaled = (m - padDeadzone) / (1.0f - padDeadzone);  // Totzone abziehen, Rest auf 0..1 dehnen
    return v < 0 ? -scaled : scaled;
}

Input::~Input() {
    if (pad_) SDL_CloseGamepad(pad_);
}
