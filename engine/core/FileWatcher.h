#pragma once
// Erkennt Aenderungen an Dateien in Ordnern (Abfrage per Zeitstempel/Groesse, ohne Betriebssystem-Hooks).
// Gedacht fuer Hot-Reload von Assets: alle paar Zehntelsekunden poll() aufrufen. Ohne OpenGL.

#include <cstdint>
#include <filesystem>
#include <vector>

class FileWatcher {
public:
    void add(const std::filesystem::path& dir) { dirs_.push_back(dir); }
    void clear() {
        dirs_.clear();
        last_ = 0;
        primed_ = false;
    }
    // true, wenn seit dem letzten Aufruf etwas hinzukam, wegfiel oder sich aenderte. Der erste Aufruf liefert false (Grundzustand).
    bool poll();
    // Aktuellen Stand als "unveraendert" merken (z.B. nach eigenem Schreiben)
    void sync();

private:
    uint64_t snapshot() const;
    std::vector<std::filesystem::path> dirs_;
    uint64_t last_ = 0;
    bool primed_ = false;
};
