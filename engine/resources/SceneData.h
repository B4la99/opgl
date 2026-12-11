#pragma once
// Szenen als reine Daten (ohne OpenGL): .scene-Dateien laden, [instance] aufloesen, Overrides anwenden, Packs patchen.
// Der App-Teil (SceneFile) zeichnet danach nur noch die fertige, flache Knotenliste.
//
//   [instance wand_links]                 setzt eine andere Szene (Prefab) hier ein; Haus -> Stadt -> ...
//   scene = wuerfel                       Name aus scenes/; "a, b, c" = pro Kopie zufaellig eine davon
//   pos = -2, 1, 0    yaw/pitch/roll = Grad    scale = 2  oder  2, 1, 2
//   repeat = 5, 1, 3  spacing = 6, 0, 6        Raster aus Kopien (Standard 1,1,1)
//   jitter = 0.5, 0, 0.5   jitter_yaw = 180    seed = 7     zufaellige, aber reproduzierbare Streuung
//   fenster.color = 1, 0.8, 0.3           Override: <Element>.<Schluessel> = Wert (Elemente verschachtelt: tuer/griff.color)
//   fenster.remove = true                 Element der eingesetzten Szene weglassen
//   Aeussere Overrides gewinnen gegen innere. Elementname = Teil nach dem Typ ([box wand] -> "wand"), ohne '.' und '/'.
//
//   Patch fuer Packs: steht in einer Pack-Datei  [scene] mode = patch  , wird sie mit der darunterliegenden Schicht
//   zusammengefuehrt (gleicher Abschnittsname -> Schluessel ersetzt/ergaenzt, remove = true -> Abschnitt entfaellt, sonst angehaengt).
//
//   Jedes Element: pos, yaw, pitch, roll (Grad), size (box/shape) / diameter (sphere) / scale (model), oder direkt matrix = 16 Zahlen.

#include "core/Config.h"

#include <functional>
#include <string>
#include <vector>

struct SceneNode {
    std::string type;   // box sphere shape model light particles sound
    std::string path;   // z.B. "haus1/tuer" (fuer Fehlermeldungen/Debug)
    Config::Section params;  // Schluessel des Elements nach Overrides
    glm::mat4 world{1.0f};   // vollstaendig: Eltern * lokal (inkl. Groesse bei box/sphere/shape/model; ohne bei light/particles/sound)
};

struct SceneData {
    std::vector<Config::Section> globals;  // env, post, camera (nur aus der Wurzelszene)
    std::vector<SceneNode> nodes;
    std::vector<std::string> warnings;  // z.B. unbekannte Overrides, fehlende Szenen
    const Config::Section* global(const char* type) const;
};

// Liefert die (ggf. zusammengefuehrte) Config einer Szene. false = nicht gefunden.
using SceneReader = std::function<bool(const std::string& name, Config& out)>;

// Aufloesen. false + error bei Zyklus, zu tiefer Verschachtelung oder fehlender Wurzelszene.
bool resolveScene(const SceneReader& reader, const std::string& name, SceneData& out, std::string& error);

// Fuehrt mehrere Textschichten (niedrig -> hoch) zusammen: Schicht mit [scene] mode = patch wird eingemischt, sonst ersetzt sie alles.
bool mergeSceneLayers(const std::vector<std::string>& layers, Config& out);

// Flacher Text (matrix = ... je Element) - zum Backen/Debuggen. Wieder ladbar.
std::string sceneToText(const SceneData& data);

// Hilfen (auch fuer Tests)
bool sceneIsType(const std::string& sectionName, const char* type);
std::string sceneElementName(const std::string& sectionName);  // "box wand" -> "wand"

class AssetFiles;
SceneReader sceneReaderFor(const AssetFiles& assets);  // liest scenes/<name>.scene mit Patch-Zusammenfuehrung
