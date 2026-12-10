#pragma once

#include "arena/sim/ArenaMap.h"
#include "arena/sim/Match.h"
#include "arena/sim/Sim.h"
#include "net/Net.h"

#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace arena {

// Client-Seite: verbindet sich, sagt die eigene Bewegung voraus (Prediction), gleicht sie mit den
// Snapshots des Hosts ab (Reconciliation) und stellt andere Spieler weich dar (Interpolation).
class ClientSession {
public:
    // Findet/laedt die Karte zu einem Dateinamen; nullptr = nicht vorhanden
    using MapProvider = std::function<const ArenaMap*(const std::string& mapFile)>;

    ClientSession(ClientTransport& transport, MapProvider provider, const SimParams& params, std::string playerName);

    // Netzwerk lesen. Einmal pro Frame.
    void update();

    // Einmal pro 1/60-s-Takt: Eingabe senden UND lokal vorhersagen. seq wird gesetzt.
    void sendInput(InputCmd cmd);

    // Einmal pro Frame: Uhr fuer Interpolation und Fehlerkorrektur weiterschieben
    void advanceClock(double dtSeconds);

    // ---- Status
    bool joined() const { return joined_; }
    bool failed() const { return failed_; }
    bool disconnected() const { return disconnected_; }
    const std::string& statusText() const { return status_; }
    int myId() const { return myId_; }
    float pingMs() const { return transport_.rttMs(); }
    const ArenaMap* map() const { return map_; }

    // ---- Eigener Spieler
    const PlayerState& local() const { return local_; }
    const PlayerState& localPrev() const { return prevLocal_; }       // Zustand vor dem letzten Takt
    glm::vec3 correction() const { return correction_; }             // abklingender Versatz nach Korrekturen

    // ---- Andere Spieler (interpoliert)
    struct RemotePlayer {
        int id = 0;
        PlayerState state;
    };
    void remotes(std::vector<RemotePlayer>& out) const;
    double renderTick() const { return estServerTick_ - interpDelayTicks; }

    struct PlayerInfo {
        std::string name;
        bool bot = false;
    };
    const std::map<int, PlayerInfo>& infos() const { return infos_; }

    // Leuchtspuren seit dem letzten Aufruf
    std::vector<ShotEvent> takeShots();

    double interpDelayTicks = 5.0;  // wie weit die Darstellung der anderen "in der Vergangenheit" liegt

private:
    struct Snap {
        uint32_t tick = 0;
        std::vector<RemotePlayer> players;
    };

    void onMessage(const std::vector<uint8_t>& data);
    void onWelcome(ByteReader& r);
    void onSnapshot(ByteReader& r);

    ClientTransport& transport_;
    MapProvider provider_;
    SimParams params_;
    std::string name_;

    bool joined_ = false;
    bool failed_ = false;
    bool disconnected_ = false;
    bool helloSent_ = false;
    std::string status_ = "Verbinde ...";
    int myId_ = -1;
    const ArenaMap* map_ = nullptr;

    PlayerState local_;
    PlayerState prevLocal_;
    bool haveLocal_ = false;
    glm::vec3 correction_{0.0f};
    std::deque<InputCmd> history_;  // gesendet, noch nicht vom Host bestaetigt
    uint32_t seq_ = 0;

    std::deque<Snap> snaps_;
    double estServerTick_ = 0.0;
    bool clockInit_ = false;

    std::map<int, PlayerInfo> infos_;
    std::vector<ShotEvent> shots_;
};

}  // namespace arena
