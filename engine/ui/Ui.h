#pragma once
// Einfache Immediate-Mode-UI: jedes Frame neu aufrufen, kein Zustand ausser dem, den du selbst haelst.
//
//   ui.begin(app.input(), app.window().pixelScale());
//   ui.panel("Einstellungen", 20, 20, 260);
//   ui.label("FPS: 60");
//   if (ui.button("Neustart")) restart();
//   ui.checkbox("Schatten", shadows);
//   ui.slider("Lautstaerke", volume, 0.0f, 1.0f);
//   ui.endPanel();
//   ui.end();                       // zeichnet (vor dem Frame-Ende, nach der 3D-Szene)
//
// Aussehen (Schrift, Farben, Abstaende) steht in config/theme.ini und laesst sich per Pack ersetzen.

#include "renderer/Renderer.h"
#include "renderer/Resources.h"
#include "resources/AssetFiles.h"
#include "window/Input.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

class Ui {
public:
    struct Theme {
        std::string fontFile = "fonts/LiberationSans-Regular.ttf";
        float fontSize = 18.0f, padding = 10.0f, spacing = 6.0f, rowHeight = 28.0f;
        glm::vec4 text{0.94f, 0.95f, 0.97f, 1.0f}, textDim{0.62f, 0.65f, 0.72f, 1.0f};
        glm::vec4 panel{0.07f, 0.08f, 0.11f, 0.88f}, panelTitle{0.12f, 0.14f, 0.2f, 0.95f};
        glm::vec4 widget{0.17f, 0.19f, 0.26f, 1.0f}, widgetHover{0.23f, 0.27f, 0.37f, 1.0f}, widgetActive{0.3f, 0.42f, 0.75f, 1.0f};
        glm::vec4 accent{0.36f, 0.55f, 1.0f, 1.0f};
    };

    Ui(Renderer& renderer, Resources& resources, const AssetFiles& assets);

    void loadTheme();            // config/theme.ini neu lesen (auch nach Resources::clear aufrufen)
    Theme theme;

    // Pro Frame: begin -> Widgets -> end. pixelScale = Window::pixelScale().
    void begin(const Input& input, float pixelScale = 1.0f);
    void end();

    // ---- Panel mit senkrechter Anordnung ----
    void panel(const std::string& title, float x, float y, float width);
    void endPanel();

    bool button(const std::string& label);
    bool checkbox(const std::string& label, bool& value);
    bool slider(const std::string& label, float& value, float min, float max);  // true, wenn veraendert
    bool textField(const std::string& id, std::string& text);                   // true bei Enter
    void label(const std::string& text, bool dim = false);
    void progress(float fraction, const std::string& text = "");                // 0..1
    void image(const Texture& texture, float width, float height);
    void separator();

    // ---- freies Zeichnen in Pixeln (links oben) ----
    void text(float x, float y, const std::string& text, const glm::vec4& color);
    void rect(float x, float y, float w, float h, const glm::vec4& color);

    void focusTextField(const std::string& idLabel) { focus_ = idFor(idLabel); }  // Tastatur an dieses Textfeld geben
    bool wantsMouse() const { return overPanel_ || active_ != 0; }  // Maus gehoert gerade der UI
    bool wantsKeyboard() const { return focus_ != 0; }               // ein Textfeld hat den Fokus

private:
    struct Cmd {
        enum class Type { Rect, Text, Image } type = Type::Rect;
        glm::vec4 rect{0.0f};  // x, y, w, h
        glm::vec4 color{1.0f};
        std::string text;
        const Texture* texture = nullptr;
    };

    unsigned idFor(const std::string& label) const;
    bool hover(const glm::vec4& r) const;
    glm::vec4 nextRow(float height);
    const Font* font() const { return font_; }

    Renderer& renderer_;
    Resources& resources_;
    const AssetFiles& assets_;
    const Font* font_ = nullptr;

    std::vector<Cmd> cmds_;
    Input const* input_ = nullptr;
    glm::vec2 mouse_{-1.0f};
    bool down_ = false, pressed_ = false, released_ = false;
    unsigned hot_ = 0, active_ = 0, focus_ = 0;

    bool inPanel_ = false;
    glm::vec2 panelPos_{0.0f};
    float panelWidth_ = 0.0f, cursorY_ = 0.0f;
    size_t panelBg_ = 0, panelTitleBg_ = 0;
    unsigned panelId_ = 0;
    std::vector<glm::vec4> panelRects_, lastPanelRects_;
    bool overPanel_ = false;
    std::string typed_;
    bool enter_ = false, backspace_ = false;
};
