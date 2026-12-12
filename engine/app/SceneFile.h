#pragma once
// Szene aus einer Textdatei: scenes/<name>.scene (ueberschreibbar per Pack). Nur Daten, keine Spiellogik.
//
//   [env]                      sky = gradient|color|cube, sky_color, sky_top, sky_horizon, ambient, exposure, fog, tonemap
//   [post]                     enabled, bloom, bloom_threshold, bloom_strength, vignette, fxaa, passes = post_pixel, param_<name> = Zahl
//   [camera]                   pos = x,y,z   look_at = x,y,z   fov = 60
//   [light sun]                type = directional|point|spot, color, intensity, pos, dir, range, inner, outer, shadow
//   Jeder Abschnitt heisst "typ" oder "typ name" (Leerzeichen!); [boxes] ist kein Typ box.
//   [box name]                 pos, size, texture, color, uv, material
//   [sphere name]              pos, diameter, material, color
//   [shape name]               shape = cube|sphere|cylinder|cone|pyramid|capsule|torus|plane|quad|triangle, pos, size, texture, color, material
//   [model name]               file, pos, yaw (Grad), scale, clip, material
//   Alle Objekte: pos, yaw/pitch/roll (Grad), oder matrix = 16 Zahlen.
//   [instance name]            scene = andere_szene  -> Prefabs, Overrides, Raster: siehe resources/SceneData.h und docs/FORMATE.md
//   [particles name]           effect (particles/<effect>.part), pos
//   [sound name]               file, pos, volume      (nur beim Laden gestartet, 3D wenn pos gesetzt)
//
// Benutzung:  SceneFile scene; scene.load(app, "demo");  ... pro Frame: scene.draw(app);

#include "app/App.h"
#include "core/Config.h"
#include "resources/SceneData.h"
#include "core/Particles.h"

#include <memory>
#include <string>
#include <vector>

class SceneFile {
public:
    // false, wenn die Datei fehlt. Setzt Umgebung, Licht und Kamera der App.
    // startSounds = false: [sound]-Eintraege nicht starten (z.B. beim erneuten Laden derselben Szene).
    bool load(App& app, const std::string& name, bool startSounds = true);
    // Zeichnet alle Objekte und aktualisiert Partikel (Zeit = app.dt()).
    void draw(App& app);

    int objectCount() const { return static_cast<int>(data_.nodes.size()); }
    const SceneData& data() const { return data_; }  // aufgeloeste, flache Knotenliste
    std::string error() const { return error_; }
    std::vector<std::string> warnings() const { return data_.warnings; }
    std::vector<std::unique_ptr<ParticleSystem>>& particles() { return particles_; }

private:
    SceneData data_;
    std::string error_;
    std::vector<std::unique_ptr<ParticleSystem>> particles_;
};
