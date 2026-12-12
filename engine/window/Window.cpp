#include "window/Window.h"

#include <glad/gl.h>

#include "core/Log.h"

#include <initializer_list>
#include <stdexcept>

namespace {

void defaultSize(int& w, int& h) {
    w = 1280;
    h = 720;
    const SDL_DisplayID display = SDL_GetPrimaryDisplay();
    if (display == 0) return;
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(display);
    if (mode && mode->w > 0 && mode->h > 0) {
        w = mode->w * 3 / 4;
        h = mode->h * 3 / 4;
    }
}

}  // namespace

Window::Window(const std::string& title, int width, int height, bool vsync) {
    auto fail = [this](const std::string& what) {
        const std::string message = what + ": " + SDL_GetError();
        if (context_) SDL_GL_DestroyContext(context_);
        if (window_) SDL_DestroyWindow(window_);
        SDL_Quit();
        throw std::runtime_error(message);
    };

    if (!SDL_Init(SDL_INIT_VIDEO)) fail("SDL_Init");
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);  // optional: ohne Gamepad-Unterstuetzung laeuft alles weiter

    if (width <= 0 || height <= 0) defaultSize(width, height);

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    // Erst mit 4x MSAA versuchen, bei Fehler ohne
    for (int samples : {4, 0}) {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, samples > 0 ? 1 : 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, samples);

        window_ = SDL_CreateWindow(title.c_str(), width, height, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
        if (window_) {
            context_ = SDL_GL_CreateContext(window_);
            if (context_) break;
            SDL_DestroyWindow(window_);
            window_ = nullptr;
        }
    }
    if (!window_) fail("SDL_CreateWindow");
    if (!context_) fail("SDL_GL_CreateContext");

    // glad laedt die GL-Funktionen aus dem Treiber. Erst NACH dem Kontext!
    if (!gladLoadGL(reinterpret_cast<GLADloadfunc>(SDL_GL_GetProcAddress))) fail("gladLoadGL");

    SDL_GL_SetSwapInterval(vsync ? 1 : 0);

    LOG_INFO("OpenGL %s | %s", reinterpret_cast<const char*>(glGetString(GL_VERSION)),
             reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
}

Window::~Window() {
    if (context_) SDL_GL_DestroyContext(context_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}

void Window::swap() {
    SDL_GL_SwapWindow(window_);
}

void Window::pixelSize(int& w, int& h) const {
    SDL_GetWindowSizeInPixels(window_, &w, &h);
}

void Window::setMouseCaptured(bool captured) {
    SDL_SetWindowRelativeMouseMode(window_, captured);
    mouseCaptured_ = captured;
}

void Window::setTitle(const std::string& title) {
    SDL_SetWindowTitle(window_, title.c_str());
}

float Window::pixelScale() const {
    int w = 0, h = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(window_, &w, &h);
    SDL_GetWindowSizeInPixels(window_, &pw, &ph);
    return w > 0 ? static_cast<float>(pw) / static_cast<float>(w) : 1.0f;
}

void Window::setTextInput(bool on) {
    if (on) SDL_StartTextInput(window_);
    else SDL_StopTextInput(window_);
}
