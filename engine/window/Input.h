#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <string>

// Sammelt Events und stellt Tastatur-/Maus-Zustand bereit.
//   beginFrame()   -> einmal pro Frame VOR dem Event-Polling
//   handleEvent()  -> fuer jedes SDL_Event
class Input {
public:
    void beginFrame();
    void handleEvent(const SDL_Event& e);

    bool down(SDL_Scancode key) const;     // gerade gedrueckt
    bool pressed(SDL_Scancode key) const;  // in diesem Frame neu gedrueckt

    bool mouseDown(int button) const;      // 1 = links, 2 = Mitte, 3 = rechts
    bool mousePressed(int button) const;   // in diesem Frame neu gedrueckt
    bool mouseReleased(int button) const;  // in diesem Frame losgelassen
    float mouseX() const { return mouseX_; }  // Position im Fenster (Fenster-Einheiten, nicht Pixel)
    float mouseY() const { return mouseY_; }
    const std::string& typed() const { return typed_; }  // in diesem Frame getippter Text (UTF-8)
    float mouseDX() const { return mouseDX_; }
    float mouseDY() const { return mouseDY_; }
    float wheel() const { return wheel_; }

    // Gamepad (das erste angeschlossene; wird automatisch geoeffnet). Achsen -1..1 (Sticks) bzw. 0..1 (Trigger), Totzone eingerechnet.
    bool padConnected() const { return pad_ != nullptr; }
    bool padDown(SDL_GamepadButton b) const { return b >= 0 && b < SDL_GAMEPAD_BUTTON_COUNT && padDown_[b]; }
    bool padPressed(SDL_GamepadButton b) const { return b >= 0 && b < SDL_GAMEPAD_BUTTON_COUNT && padPressed_[b]; }
    float padAxis(SDL_GamepadAxis a) const;
    float padDeadzone = 0.2f;
    Input() = default;
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;
    ~Input();
    bool quitRequested() const { return quit_; }

private:
    static bool valid(SDL_Scancode key) { return key >= 0 && key < SDL_SCANCODE_COUNT; }

    std::array<bool, SDL_SCANCODE_COUNT> down_{};
    std::array<bool, SDL_SCANCODE_COUNT> pressed_{};
    std::array<bool, 8> mouse_{};
    std::array<bool, 8> mousePressed_{};
    std::array<bool, 8> mouseReleased_{};
    float mouseX_ = 0.0f;
    float mouseY_ = 0.0f;
    std::string typed_;
    float mouseDX_ = 0.0f;
    float mouseDY_ = 0.0f;
    float wheel_ = 0.0f;
    SDL_Gamepad* pad_ = nullptr;
    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> padDown_{};
    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> padPressed_{};
    std::array<float, SDL_GAMEPAD_AXIS_COUNT> padAxis_{};
    bool quit_ = false;
};
