#pragma once
// Eingebaute Befehlszeile: Befehle und Variablen registrieren, Zeilen ausfuehren. Ohne OpenGL, gut testbar.
//
//   console.command("spawn", "spawn <anzahl>  erzeugt Gegner", [&](const std::vector<std::string>& a) { ...; return "ok"; });
//   console.variable("speed", &player.speed);           // float, int, bool oder std::string
//   console.execute("speed 8");      // setzt
//   console.execute("speed");        // "speed = 8"
//   console.execute("help");         // Liste aller Befehle
//
// Anzeige: im UI-Block des Spiels  app.drawConsole()  (App::toggleConsole / Aktion "console", Standard F1).

#include <functional>
#include <map>
#include <string>
#include <vector>

class Console {
public:
    using Handler = std::function<std::string(const std::vector<std::string>& args)>;

    Console();

    void command(const std::string& name, const std::string& help, Handler fn);
    void variable(const std::string& name, float* v, const std::string& help = "");
    void variable(const std::string& name, int* v, const std::string& help = "");
    void variable(const std::string& name, bool* v, const std::string& help = "");
    void variable(const std::string& name, std::string* v, const std::string& help = "");

    // Fuehrt eine Zeile aus ("befehl arg1 \"arg mit leerzeichen\""), schreibt Ein- und Ausgabe ins Log und gibt die Antwort zurueck.
    std::string execute(const std::string& line);

    // Zerlegt eine Zeile in Woerter ("..." fasst zusammen, \" und \\ maskieren)
    static std::vector<std::string> split(const std::string& line);

    const std::vector<std::string>& lines() const { return log_; }
    void print(const std::string& text);
    std::vector<std::string> names() const;  // alle Befehle und Variablen, sortiert
    // Vervollstaendigung: Namen, die mit prefix beginnen
    std::vector<std::string> complete(const std::string& prefix) const;

    bool open = false;
    // Eingabezeile und Verlauf (fuer die Anzeige in App::drawConsole)
    std::string input;
    void historyStep(int direction);  // -1 = aelter, +1 = neuer; setzt `input`

private:
    struct Entry {
        std::string help;
        Handler fn;
    };
    void addVar(const std::string& name, const std::string& help, std::function<std::string()> get, std::function<std::string(const std::string&)> set);

    std::map<std::string, Entry> entries_;
    std::vector<std::string> log_;
    std::vector<std::string> history_;
    int historyPos_ = -1;
};
