#pragma once

#include <SDL3/SDL.h>

#include <string>

// SDL-Fenster mit OpenGL-3.3-Core-Kontext. Initialisiert SDL und glad.
// Wirft std::runtime_error, wenn etwas schiefgeht.
class Window {
public:
    // width/height <= 0: 3/4 der Groesse des Hauptbildschirms (Fallback 1280x720)
    explicit Window(const std::string& title, int width = 0, int height = 0, bool vsync = true);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    void swap();
    void pixelSize(int& w, int& h) const;
    void setMouseCaptured(bool captured);
    bool mouseCaptured() const { return mouseCaptured_; }
    void setTitle(const std::string& title);
    float pixelScale() const;                 // Pixel pro Fenster-Einheit (High-DPI), fuer Mausposition
    void setTextInput(bool on);               // Tippen (Input::typed) an/aus

private:
    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
    bool mouseCaptured_ = false;
};
