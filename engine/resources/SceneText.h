#pragma once
// Zeilenweises Bearbeiten von INI-/.scene-Text, ohne Kommentare, Reihenfolge oder Zeilenenden zu zerstoeren.
// Der Editor nutzt das, damit du parallel in nvim weiterarbeiten kannst. Ohne OpenGL.

#include <string>
#include <utility>
#include <vector>

namespace scenetext {

// Abschnittsnamen in Reihenfolge ("box ground", "instance haus1" ...)
std::vector<std::string> sectionNames(const std::string& text);
bool hasSection(const std::string& text, const std::string& section);

// Setzt key im ersten Abschnitt mit diesem Namen: ersetzt den Wert (Kommentar am Zeilenende bleibt) oder haengt eine Zeile an.
// false, wenn der Abschnitt fehlt.
bool setKey(std::string& text, const std::string& section, const std::string& key, const std::string& value);
bool removeKey(std::string& text, const std::string& section, const std::string& key);

// Haengt einen neuen Abschnitt am Ende an.
void appendSection(std::string& text, const std::string& header, const std::vector<std::pair<std::string, std::string>>& entries);

}  // namespace scenetext
