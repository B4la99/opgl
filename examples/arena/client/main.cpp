#include "arena/client/ArenaApp.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

void printHelp() {
    std::puts(
        "Arena\n"
        "\n"
        "  game                         Host mit Bots (Standard), Mitspieler koennen beitreten\n"
        "  game solo                    Nur du und Bots, kein Netzwerk\n"
        "  game host [--port N] [--bots N] [--map maps/x.map]\n"
        "  game join <adresse[:port]>   Einem Host beitreten\n"
        "\n"
        "  --name <name>   Spielername   (sonst config/client.ini)\n"
        "  --port <n>      UDP-Port      (sonst config/match.ini)\n"
        "  --bots <n>      Anzahl Bots   (sonst config/match.ini)\n"
        "\n"
        "Steuerung: WASD, Maus, Leertaste = Springen (an der Wand: Wandsprung), Shift/Q = Dash,\n"
        "Linksklick = Nahkampf-Kombo, Rechtsklick/E = Schiessen, Tab = Maus freigeben,\n"
        "F5 = Texturen/Modelle/Shader neu laden, Esc = Beenden");
}

}  // namespace

int main(int argc, char** argv) {
    AppOptions options;
    options.startDir = std::filesystem::absolute(argv[0]).parent_path().string();

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&](const char* what) -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s braucht einen Wert\n", what);
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "-h" || a == "--help" || a == "help") {
            printHelp();
            return 0;
        } else if (a == "host") {
            options.mode = AppOptions::Mode::Host;
        } else if (a == "solo") {
            options.mode = AppOptions::Mode::Host;
            options.listen = false;
        } else if (a == "join") {
            options.mode = AppOptions::Mode::Join;
            std::string addr = next("join");
            const size_t colon = addr.rfind(':');
            if (colon != std::string::npos) {
                options.port = std::atoi(addr.c_str() + colon + 1);
                addr = addr.substr(0, colon);
            }
            options.address = addr;
        } else if (a == "--port") {
            options.port = std::atoi(next("--port").c_str());
        } else if (a == "--bots") {
            options.bots = std::atoi(next("--bots").c_str());
        } else if (a == "--name") {
            options.name = next("--name");
        } else if (a == "--map") {
            options.map = next("--map");
        } else {
            std::fprintf(stderr, "Unbekannt: %s (game --help)\n", a.c_str());
            return 2;
        }
    }

    try {
        ArenaApp app(options);
        return app.run();
    } catch (const std::exception& e) {
        std::cerr << "Fehler: " << e.what() << "\n";
        return 1;
    }
}
