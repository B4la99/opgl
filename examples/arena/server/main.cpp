// Dedicated Server: dasselbe Match und dieselbe HostSession wie im Spiel, nur ohne Fenster und ohne
// lokalen Spieler. Damit ersetzt ein Server spaeter den "Host-Spieler", ohne dass sich Client oder
// Spielregeln aendern.

#include "arena/sim/GameData.h"
#include "arena/sim/Host.h"
#include "arena/sim/Match.h"
#include "core/Log.h"
#include "net/Net.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

namespace {

std::atomic<bool> g_stop{false};
void onSignal(int) {
    g_stop = true;
}

}  // namespace

int main(int argc, char** argv) {
    int port = -1;
    int bots = -1;
    std::string mapFile;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if ((a == "--port" || a == "--bots" || a == "--map") && i + 1 < argc) {
            const std::string v = argv[++i];
            if (a == "--port") port = std::atoi(v.c_str());
            else if (a == "--bots") bots = std::atoi(v.c_str());
            else mapFile = v;
        } else {
            std::printf("Benutzung: arena_server [--port N] [--bots N] [--map maps/x.map]\n");
            return a == "--help" || a == "-h" ? 0 : 2;
        }
    }

    arena::GameData data;
    std::string error;
    const std::filesystem::path exeDir = std::filesystem::absolute(argv[0]).parent_path();
    if (!data.load(exeDir, error) && !data.load(std::filesystem::current_path(), error)) {
        LOG_ERROR("%s", error.c_str());
        return 1;
    }

    if (mapFile.empty()) mapFile = data.match().getString("match", "map", "maps/arena01.map");
    const arena::ArenaMap* map = data.map(mapFile);
    if (!map) return 1;
    if (port < 0) port = data.match().getInt("match", "port", 7777);
    if (bots < 0) bots = data.match().getInt("match", "bots", 3);

    arena::Match match(*map, data.params());
    for (int i = 0; i < bots; ++i) match.addPlayer("Bot " + std::to_string(i + 1), true);

    auto server = createEnetServer(static_cast<uint16_t>(port), arena::kMaxPlayers, error);
    if (!server) {
        LOG_ERROR("%s", error.c_str());
        return 1;
    }
    arena::HostSession host(*server, match);

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    LOG_INFO("Server laeuft: Karte %s, %d Bots. Beenden mit Strg+C.", mapFile.c_str(), bots);

    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    auto lastReport = previous;
    while (!g_stop) {
        const auto now = Clock::now();
        host.update(std::chrono::duration<double>(now - previous).count());
        previous = now;

        if (now - lastReport > std::chrono::seconds(30)) {
            lastReport = now;
            LOG_INFO("Spieler online: %d, im Match: %d", host.humanCount(), match.playerCount());
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    LOG_INFO("Server beendet");
    return 0;
}
