#pragma once

#include "window/Actions.h"
#include "window/Input.h"
#include "window/Window.h"
#include "arena/sim/Client.h"
#include "arena/sim/GameData.h"
#include "arena/sim/Host.h"
#include "arena/sim/Match.h"
#include "resources/Animator.h"
#include "net/Net.h"
#include "renderer/Renderer.h"
#include "renderer/Resources.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

struct AppOptions {
    enum class Mode { Host, Join };
    Mode mode = Mode::Host;
    std::string address = "127.0.0.1";  // nur Join
    int port = -1;                      // -1 = aus config/match.ini
    int bots = -1;                      // -1 = aus config/match.ini
    std::string name;                   // leer = aus config/client.ini
    std::string map;                    // leer = aus config/match.ini
    bool listen = true;                 // Host: Mitspieler zulassen
    std::string startDir;               // Ordner, ab dem assets/ gesucht wird
};

// Spiel-Client. Im Host-Modus laeuft zusaetzlich das Match im selben Prozess; der lokale Spieler
// ist dann nur ein Client, der ueber Loopback verbunden ist (gleicher Weg wie jeder andere Spieler).
class ArenaApp {
public:
    explicit ArenaApp(const AppOptions& options);
    ~ArenaApp();

    int run();

private:
    bool setupNetwork();
    arena::InputCmd buildInput() const;
    void drawWorld(float alpha, float frameDt);
    void drawCharacter(int id, const arena::PlayerState& st, const glm::vec3& pos, float dt);
    void drawHud(int w, int h);
    void updateTitle();
    void reloadAssets();
    void loadActions();

    AppOptions options_;
    arena::GameData data_;
    std::unique_ptr<Window> window_;
    Input input_;
    Actions actions_;  // Tasten aus config/input.ini (Pack-ueberschreibbar)
    std::unique_ptr<Resources> resources_;
    std::unique_ptr<Renderer> renderer_;

    // Netzwerk / Spiel
    std::unique_ptr<arena::Match> match_;
    std::unique_ptr<LoopbackHub> hub_;
    std::unique_ptr<ServerTransport> enetServer_;
    MultiServer multi_;
    std::unique_ptr<arena::HostSession> host_;
    std::unique_ptr<ClientTransport> clientTransport_;
    std::unique_ptr<arena::ClientSession> session_;

    // Darstellung
    float yaw_ = 0.0f;
    float pitch_ = -0.2f;
    float sensitivity_ = 0.0022f;
    float fovDeg_ = 70.0f;
    float camDistance_ = 4.5f;
    float camShoulder_ = 0.6f;
    float camHeight_ = 1.5f;
    glm::mat4 view_{1.0f};
    glm::vec3 camPos_{0.0f};

    std::map<int, AnimPlayer> anims_;
    std::map<int, float> lastAttack_;  // letzte attackTime je Spieler (neuer Schlag = Animation von vorn)
    struct Tracer {
        glm::vec3 from, to;
        float life;
    };
    std::vector<Tracer> tracers_;
    std::vector<arena::ClientSession::RemotePlayer> remotes_;

    double titleTimer_ = 0.0;
    float hitFlash_ = 0.0f;
    float lastHealth_ = 100.0f;
};
