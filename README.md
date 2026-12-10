# Engine (SDL3 + OpenGL 3.3) – Leinwand mit getrennten Modulen

Ein Include für alles: `#include "Engine.h"` (oder nur die Einzel-Header).

| Modul (`engine/…`) | Inhalt | Abhängigkeit |
|---|---|---|
| `core` | Log, Config (INI), Bytes, ECS, Transform | glm |
| `resources` | Packs (AssetFiles), glTF-Modelle, Animation | core – kein GL, kein SDL |
| `physics` | AABB-Kollision, Raycast | core |
| `net` | UDP (ENet) und Loopback | core |
| `window` | Fenster + Input | SDL3, glad |
| `renderer` | Shader, Texturen, Meshes, Renderer, GPU-Cache | resources, glad |
| `app` | `App`-Klasse: alles in einem Objekt (Kurzform) | window, renderer |

CMake: je Modul ein Target (`engine_core`, `engine_window`, …). `engine` linkt alle. Nur das Nötige linken geht auch,
z. B. ein Server nur `engine_core engine_resources engine_net`.

## Kurzform in 10 Zeilen
```cpp
#include "Engine.h"
int main() {
    App app("Titel");
    while (app.frame()) {
        app.box({0, 0.5f, 0}, {1, 1, 1}, "crate");
        app.model("models/character.glb", {2, 0, 0}, app.time(), "run");
    }
}
```
Eingebaut: WASD/Maus-Kamera, Shift schneller, Tab Maus frei, F5 Reload, Esc Ende.

## Renderer (Godot-3D-artig, ohne Node-System)
- **Materialien** als Dateien: `materials/<name>.mat` wählt Shader, Zustand (cull/blend/depth), Werte und eigene Parameter/Texturen.
  Beispiele: `default`, `metal`, `glass`, `toon` (eigener Shader), `crate`, `unlit`.
- **Shader** sind Dateien (`shaders/<name>.vert/.frag`) mit `#include "datei.glsl"`; ein Pack kann sie ersetzen; F5 lädt neu.
- **PBR** (Metallic/Roughness, Normal-Map, ORM, Emissive) – glTF-Materialien werden übernommen.
- **Licht**: bis 8 (Directional, Point, Spot), `renderer.setLights({...})`; **Schatten** für ein Directional-Licht (PCF).
- **Himmel**: Verlauf, Farbe oder Cubemap (`textures/<name>_px/nx/py/ny/pz/nz.png`), Sonne, Nebel, Tonemapping (ACES), Belichtung → `renderer.env`.
- **Noch nicht**: Post-Processing (Bloom, SSAO), Schatten für Point/Spot, Partikel, Audio, Physik (nur AABB), UI/Text, Szenenformat.

## Beispiele (`examples/`)
- `showcase`: Materialien, Licht, Schatten, Toon-Shader (`showcase --shot bild.ppm` speichert ein Bild).
- `hello`: leere Leinwand (Fenster, Packs, Kamera, Modell, F5-Reload). Zum Kopieren für ein eigenes Spiel.
- `arena`: größeres Beispiel (Host/Client/Server, Wandlauf, Kampf). Abschalten mit `-DBUILD_ARENA=OFF`.

## Bauen
Voraussetzung `glad/` (GL 3.3 core): `python -m pip install glad2` und `python -m glad --api gl:core=3.3 --out-path glad c`

    cmake -B build
    cmake --build build --config Release
    .\build\Release\hello.exe

## Ressourcen (wie Resource-Packs / osu-Skins)
Lose Dateien: PNG, glTF/GLB, INI, GLSL. `assets/base` zuerst, danach `packs/<name>/` alphabetisch; später überschreibt früher.
Ordner mit `_` oder `.` am Anfang sind aus. Gleicher Pfad = Override (z. B. `packs/x/textures/wall.png`).
F5 im Beispiel: Texturen, Modelle, Shader neu laden. Platzhalter: `python tools/gen_assets.py`.


## Weitere Module (alles optional, alles Daten + kleine Klassen)

| Modul | Was | Datei/Ordner |
|---|---|---|
| `engine_ui` | Immediate-Mode-UI: panel, button, checkbox, slider, textField, label, progress, image. Theme in `config/theme.ini`, Schrift `fonts/*.ttf` | `app.ui()` |
| `engine_audio` | Mixer (WAV/OGG), 3D-Pan, Busse sfx/music, Loop, Pitch. Ohne Geraet still | `app.audio().play("shot")` |
| Partikel | `particles/*.part` (rate, lifetime, speed, spread, gravity, Farbe, additiv/alpha) | `ParticleSystem` + `renderer.drawParticles()` |
| `engine_physics3d` | Jolt: Box/Sphere/Capsule/Mesh, Static/Dynamic/Kinematic, Raycast, Contacts, Sensoren, CharacterVirtual. CMake `-DENGINE_PHYSICS3D=OFF` schaltet es ab | `PhysicsWorld`, `PhysicsCharacter` |
| Post-Processing | HDR + 4xMSAA + Bloom + Tonemapping + Vignette + FXAA | `renderer.post.enabled = true` |
| Szene | `scenes/*.scene`: env, post, camera, light, box, sphere, model, particles, sound | `SceneFile::load(app, "demo")` / `scene.draw(app)` |

Beispiele: `hello` (unter 20 Zeilen), `scene` (laedt `demo.scene`), `showcase` (Materialien, Licht, UI, Audio, Partikel, Bloom).
Shader pro Objekt/Material waehlbar (`materials/*.mat`, `shader = toon`), eigene Shader in `shaders/` mit `#include`.
Packs: `packs/<name>/` ueberschreibt `assets/base/` Datei fuer Datei; F5 laedt neu.

## Freiheit: was du ueberall ersetzen kannst

- **Eigene Uniforms pro Objekt:** `DrawOverrides ov; ov.set("pulse", 0.5f);` -> im Shader `uniform float u_pulse;` (auch vec2/3/4).
- **Eigene Post-Shader:** `renderer.post.passes = {"post_grayscale"}; renderer.post.params = {{"amount", glm::vec4(1,0,0,0), 1}};`
  Vorlage: `shaders/post_grayscale.frag` (Uniforms `uTex`, `uTexel`, `uTime`).
- **Rohes OpenGL mittendrin:** `renderer.drawCallback([&]{ /* eigene glDraw... */ });` laeuft in der Opaque-Phase.
- **Eigene Meshes/Materialien:** `GpuMesh` aus eigenen Vertices + `drawMesh(mesh, transform, material, overrides)`.
- **Ohne App:** Window, Resources, Renderer, Ui, Audio sind einzeln benutzbar; `App` ist nur eine Huelle.
- Shader, Materialien, Szenen, Partikel, Sounds, Schrift, Theme und Tasten sind Dateien und per Pack ueberschreibbar.

## Beispiel `dome` (kleiner Dome-Keeper-Klon)

Graben (WASD gegen Erde laufen), Erz in die Kuppel tragen, Upgrades kaufen; wenn der Timer ablaeuft, Monster mit Maus + linker Taste per Laser abwehren.
Logik in `examples/dome/Dome.h` (ohne OpenGL, getestet in `engine_tests`), Darstellung in `main.cpp` (~200 Zeilen).
