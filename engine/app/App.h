#pragma once
// Einfachste Art, die Engine zu benutzen: ein Objekt, eine Schleife, ein paar Zeichenbefehle.
//
//   App app("Titel");
//   while (app.frame()) {
//       app.box({0, 0.5f, 0}, {1, 1, 1}, "crate");
//       app.model("models/character.glb", {2, 0, 0}, app.time(), "run");
//   }
//
// Die App entscheidet NICHTS fuer dich: keine festen Tasten, keine feste Kamera-Steuerung, keine feste GUI.
//   - Tasten sind Aktionen aus config/input.ini:  app.pressed("quit"), app.down("forward") ...
//   - Kamera-Bewegung ist optional (FlyCamera) oder dein eigener Code; die App setzt nur View/Projection.
//   - GUI zeichnest du selbst ueber app.renderer() (beginHud/hudRect/endHud) oder ein eigenes Modul.
// frame() endet nur, wenn das Fenster geschlossen wird.

#include "core/Console.h"
#include "core/FileWatcher.h"
#include "core/Math.h"
#include "renderer/Renderer.h"
#include "renderer/Resources.h"
#include "resources/Animator.h"
#include "resources/AssetFiles.h"
#include "audio/Audio.h"
#include "ui/Ui.h"
#include "window/Actions.h"
#include "window/Input.h"
#include "window/Window.h"

#include <glm/glm.hpp>

#include <map>
#include <memory>
#include <string>

struct AppOptions {
    std::string title = "Engine";
    int width = 0, height = 0;  // 0 = automatisch
    bool vsync = true;
    std::string root;           // Projektordner; leer = von hier nach oben suchen
};

struct Camera {
    glm::vec3 pos{0.0f, 3.0f, 8.0f};
    float yaw = 0.0f;     // 0 = Blick nach -z
    float pitch = -0.2f;  // Radiant, negativ = nach unten
    float fov = 60.0f;    // Grad
    float speed = 6.0f;   // wird nur von FlyCamera benutzt

    void lookAt(const glm::vec3& eye, const glm::vec3& target);
};

class App {
public:
    explicit App(const AppOptions& options = {});
    static AppOptions optionsFor(const std::string& title) {
        AppOptions o;
        o.title = title;
        return o;
    }
    explicit App(const std::string& title) : App(optionsFor(title)) {}
    ~App();

    // Ein Frame beginnen: Eingabe lesen, Zeit, Bildschirm loeschen, Kamera an den Renderer geben. false = Fenster zu.
    bool frame();

    // ---- zeichnen (zwischen zwei frame()-Aufrufen) ----
    // material = Name aus materials/ ("" = default). texture = Name aus textures/ ("" = die des Materials).
    void box(const glm::vec3& center, const glm::vec3& size, const std::string& texture = "",
             const glm::vec3& color = glm::vec3(1.0f), float uvScale = 1.0f, const std::string& material = "");
    // Gedrehte/skalierte Box: Einheitswuerfel * transform (z.B. Transform::at(p).yaw(a).size(2, 1, 4)).
    void box(const glm::mat4& transform, const std::string& texture = "", const glm::vec3& color = glm::vec3(1.0f), float uvScale = 1.0f,
             const std::string& material = "");
    // Beliebige Form (Shape::Cone, Torus, Triangle ...) mit Transform (oder jeder glm::mat4). Alle Formen sind 1 gross: size() bestimmt das Mass.
    //   app.shape(Shape::Cone, Transform::at({0, 1, 0}).yaw(app.time()).size(1, 2, 1), "toon", {1, 0.5f, 0});
    void shape(Shape shape, const glm::mat4& transform, const std::string& material = "", const glm::vec3& color = glm::vec3(1.0f),
               const std::string& texture = "");
    void sphere(const glm::vec3& center, float diameter, const std::string& material = "", const glm::vec3& color = glm::vec3(1.0f));
    // Modell aus models/. yaw in Radiant. clip = Animationsname ("" = keine). id trennt mehrere Instanzen.
    void model(const std::string& file, const glm::vec3& pos, float yaw = 0.0f, const std::string& clip = "",
               float scale = 1.0f, int id = 0, const std::string& material = "");
    // Wie model(), aber mit voller Matrix (Position, Drehung, Groesse).
    void model(const std::string& file, const glm::mat4& transform, const std::string& clip = "", int id = 0,
               const std::string& material = "");
    // true, wenn der (nicht loopende) Clip dieser Modell-Instanz zu Ende ist (fuer AnimStateMachine::update)
    // Abspielart der naechsten model()-Aufrufe dieser Instanz (Standard: loop, Tempo 1, Blende 0.15 s). sm.loop()/speed()/fade() passen.
    void animStyle(const std::string& file, int id, bool loop, float speed = 1.0f, float fadeSeconds = 0.15f);
    bool animFinished(const std::string& file, int id = 0) const;
    void line(const glm::vec3& a, const glm::vec3& b, const glm::vec3& color = glm::vec3(1.0f), float thickness = 0.05f);

    // ---- abfragen ----
    bool down(const std::string& action) const { return actions.down(input_, action); }
    bool pressed(const std::string& action) const { return actions.pressed(input_, action); }
    void reload();
    void quit() { quitRequested_ = true; }
    // Hot-Reload: beobachtet assets/ und packs/ (alle 0,4 s). Aenderung -> pollReload() laedt Ressourcen neu und liefert true
    // (dann Szene/Daten, die du selbst aus Dateien gebaut hast, neu laden). Typisch: if (app.pollReload()) scene.load(app, "level");
    void watchAssets(bool on);
    bool pollReload();
    void assetsSynced() { watcher_.sync(); }  // nach eigenem Schreiben von Asset-Dateien aufrufen, damit es nicht als Aenderung zaehlt
    // Konsole (F1, Aktion "console"): Befehle/Variablen registrieren, app.console().variable("speed", &speed);
    // Zeichnen im UI-Block: app.ui().begin(...); ...; app.drawConsole(); app.ui().end();
    Console& console() { return console_; }
    void drawConsole(float width = 640.0f);
    // Debug: FPS, Frame-Zeit und Zeichenaufrufe im Fenstertitel (aktualisiert 2x pro Sekunde)
    bool debugTitle = false;
    // Debug-Zeichnen (Linien, immer sichtbar waehrend des Frames)
    void debugBox(const glm::vec3& mn, const glm::vec3& mx, const glm::vec3& color = glm::vec3(1, 1, 0));
    void debugBox(const glm::mat4& transform, const glm::vec3& color = glm::vec3(1, 1, 0));  // Einheitswuerfel * transform
    void debugAxes(const glm::mat4& transform, float length = 1.0f);                           // x rot, y gruen, z blau
    void screenshot(const std::string& path);  // aktuelles Bild als .ppm speichern  // Texturen, Modelle, Shader und input.ini neu laden
    // Kamera-Matrizen und Maus-Strahl (aus camera + Fenstergroesse). Fuer Picking, Zielen, Platzieren.
    Mat4 view() const;
    Mat4 projection() const;
    math::Ray mouseRay() const;  // Strahl durch den Mauszeiger
    float dt() const { return dt_; }
    float time() const { return static_cast<float>(time_); }  // Sekunden seit Start
    double timeExact() const { return time_; }
    int width() const { return w_; }
    int height() const { return h_; }

    // ---- Zugriff auf die Teile ----
    Camera camera;
    Actions actions;  // aus config/input.ini; zur Laufzeit mit actions.bind("jump", "Space") aenderbar
    glm::vec3 sky{0.45f, 0.6f, 0.8f};
    Window& window() { return *window_; }
    Renderer& renderer() { return *renderer_; }
    Resources& resources() { return *resources_; }
    Audio& audio() { return *audio_; }  // Hoerer folgt automatisch der Kamera
    Ui& ui() { return *ui_; }  // ui().begin(app.input(), app.window().pixelScale()) ... ui().end()
    AssetFiles& assets() { return assets_; }
    Input& input() { return input_; }

private:
    void loadActions();

    AssetFiles assets_;
    std::unique_ptr<Window> window_;
    std::unique_ptr<Resources> resources_;
    std::unique_ptr<Renderer> renderer_;
    std::unique_ptr<Ui> ui_;
    std::unique_ptr<Audio> audio_;
    Input input_;
    Console console_;
    FileWatcher watcher_;
    bool watching_ = false;
    bool quitRequested_ = false;
    double nextPoll_ = 0.0, nextTitle_ = 0.0;
    std::string baseTitle_;
    struct Anim {
        std::unique_ptr<AnimPlayer> player;
        std::string clip;
        bool loop = true;
        float speed = 1.0f, fade = 0.15f;
    };
    std::map<std::string, Anim> anims_;
    bool inFrame_ = false;
    float dt_ = 0.0f;
    double time_ = 0.0, lastTicks_ = 0.0;  // double: nach Stunden Laufzeit sonst ungenau
    int w_ = 1, h_ = 1;
};
