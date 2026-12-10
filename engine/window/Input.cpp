#include "window/Input.h"

void Input::beginFrame() {
    pressed_.fill(false);
    mousePressed_.fill(false);
    mouseReleased_.fill(false);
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
