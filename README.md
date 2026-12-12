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

## Eigenes Spiel ausserhalb dieses Ordners

Kopiere `templates/mein_spiel` irgendwohin, setze in dessen `CMakeLists.txt` den Pfad `ENGINE_DIR` auf diesen Ordner und baue mit `cmake -S . -B build` / `cmake --build build --config Release`. Eigene Dateien liegen im Spiel unter `assets/base/` und ueberschreiben gleichnamige der Engine. Start im Spiel-Ordner.

## Werkzeuge im Alltag

- **Hot-Reload:** `app.watchAssets(true)` und im Loop `if (app.pollReload()) { /* eigene Daten neu laden */ }`. Datei speichern genuegt.
- **Debug:** `app.debugTitle = true` (FPS, Zeichenaufrufe, weggeschnittene Objekte im Titel), `app.debugBox(...)`, `app.debugAxes(...)`.
- **Culling:** automatisch (`renderer.cullingEnabled`), Schatten-Pass zeichnet weiter alles.
- **Instancing:** automatisch: gleiche Objekte (Mesh, Material, Overrides) gehen in einem Aufruf raus, auch im Schatten-Pass (83 -> 6 Aufrufe in `scene stadt`). Eigene Vertex-Shader brauchen `#ifdef INSTANCED` wie `pbr.vert`, sonst werden sie einzeln gezeichnet. Aus: `renderer.instancing = false` oder Umgebungsvariable `OPGL_NO_INSTANCING=1`.
- **Konsole:** F1. `app.console().variable("speed", &speed)`, `app.console().command(...)`, im UI-Block `app.drawConsole()`. Eingebaut: `help stats reload screenshot quit instancing culling shadows post bloom vignette fxaa exposure fog fov`.
- **Animations-Zustandsautomat:** `AnimStateMachine` (Datei `anim/<name>.anim`, Format im Kopf von `resources/AnimStateMachine.h`): `sm.set("speed", v); sm.trigger("attack"); sm.update(app.animFinished(file, id)); app.animStyle(file, id, sm.loop(), sm.speed(), sm.fade()); app.model(file, t, sm.clip(), id);`
- **Gamepad:** in `config/input.ini` z.B. `jump = Space, Pad A`, `left = A, Pad LeftX-`; analog per `app.actions.value(app.input(), "right")`.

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
Die `App` baut nichts fest ein: keine Tasten, keine Kamera-Steuerung, keine GUI. `FlyCamera` ist optional, Tasten kommen aus `config/input.ini`.

## Renderer (Godot-3D-artig, ohne Node-System)
- **Materialien** als Dateien: `materials/<name>.mat` wählt Shader, Zustand (cull/blend/depth), Werte und eigene Parameter/Texturen.
  Beispiele: `default`, `metal`, `glass`, `toon` (eigener Shader), `crate`, `unlit`.
- **Shader** sind Dateien (`shaders/<name>.vert/.frag`) mit `#include "datei.glsl"`; ein Pack kann sie ersetzen; F5 lädt neu.
- **PBR** (Metallic/Roughness, Normal-Map, ORM, Emissive) – glTF-Materialien werden übernommen.
- **Licht**: bis 8 (Directional, Point, Spot), `renderer.setLights({...})`; **Schatten** für ein Directional-Licht (PCF).
- **Himmel**: Verlauf, Farbe oder Cubemap (`textures/<name>_px/nx/py/ny/pz/nz.png`), Sonne, Nebel, Tonemapping (ACES), Belichtung → `renderer.env`.
- **Noch nicht**: SSAO, Schatten für Point/Spot, Cascaded Shadow Maps, vorgefilterte Umgebungsbeleuchtung (IBL), Instancing.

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
F5 im Beispiel: Texturen, Modelle, Shader neu laden. Texturen, Modell, Karte und Sounds liegen fertig im Repo. Neu erzeugen nur bei Bedarf: `python tools/gen_assets.py` (Texturen, Modell, Karte) und `python tools/gen_sounds.py` (Sounds).


## Weitere Module (alles optional, alles Daten + kleine Klassen)

| Modul | Was | Datei/Ordner |
|---|---|---|
| `engine_ui` | Immediate-Mode-UI: panel, button, checkbox, slider, textField, label, progress, image. Theme in `config/theme.ini`, Schrift `fonts/*.ttf` | `app.ui()` |
| `engine_audio` | Mixer (WAV/OGG), 3D-Pan, Busse sfx/music, Loop, Pitch. Ohne Geraet still | `app.audio().play("shot")` |
| Partikel | `particles/*.part` (rate, lifetime, speed, spread, gravity, Farbe, additiv/alpha) | `ParticleSystem` + `renderer.drawParticles()` |
| `engine_physics3d` | Jolt: Box/Sphere/Capsule/Mesh, Static/Dynamic/Kinematic, Raycast, Contacts, Sensoren, CharacterVirtual. CMake `-DENGINE_PHYSICS3D=OFF` schaltet es ab | `PhysicsWorld`, `PhysicsCharacter` |
| Post-Processing | HDR + 4xMSAA + Bloom + Tonemapping + Vignette + FXAA | `renderer.post.enabled = true` |
| Szene | `scenes/*.scene`: env, post, camera, light, box, sphere, shape, model, particles, sound, instance (Prefabs) | `SceneFile::load(app, "demo")` / `scene.draw(app)` |

Beispiele: `editor` (Szenen-Editor, schreibt .scene-Text), `hello` (unter 20 Zeilen), `scene` (laedt `demo.scene`; `scene stadt` = Prefabs: Wuerfel -> Haus -> Stadt), `showcase` (Materialien, Licht, UI, Audio, Partikel, Bloom).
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

## Formen, Transform, Fertig-Shader

```cpp
app.shape(Shape::Cone, Transform::at({0, 1, 0}).yaw(app.time()).size(1, 2, 1), "toon", {1, 0.5f, 0});
app.shape(Shape::Torus, Transform::at({3, 1, 0}).pitch(0.5f), "wireframe");
const glm::mat4 m = Transform::at({0, 5, 0}) * Transform::at({1, 0, 0});   // Eltern * Kind
```
- **Formen** (`resources/Shapes.h`, alle 1 gross, `size()` bestimmt das Mass): Cube, Sphere, Cylinder, Cone, Pyramid, Capsule, Torus, Plane, Quad, Triangle.
- **Transform** ersetzt Matrizen: `at / moved / yaw / pitch / roll / size`, `forward() / up() / right()`; ueberall, wo `glm::mat4` verlangt wird, geht auch eine Transform.
- **Fertige Materialien** (`materials/*.mat`, einfach als Name angeben): `default` (PBR), `unlit`, `toon`, `metal`, `glass`, `normals` (Debug), `checker`, `gradient`, `hologram` (leuchtender Rand), `wireframe`. Eigene: .mat kopieren, `shader` und `[params]` aendern.
- Beispiel `shapes` zeigt alles.

## Mathe: `core/Math.h`

Ein Header fuer alles mit Vektoren/Matrizen (`#include "core/Math.h"`, ist in `Engine.h` drin). Konventionen: rechtshaendig, +y oben, Blick nach -z, Radiant, Euler-Reihenfolge der Transform Roll -> Pitch -> Yaw.

| Was | API |
|---|---|
| Typen | `Vec2 Vec3 Vec4 Mat3 Mat4 Quat` |
| Transform | `Transform::at(p).yaw(a).pitch(b).size(2)`, `.facing(dir)`, `.lookAt(ziel)`, `.forward()/up()/right()` |
| Matrizen | `math::perspective(fovGrad, aspect)`, `ortho`, `lookAt`, `compose(pos, euler, scale)`, `decompose(mat)`, `point(m, p)`, `dir(m, d)` |
| Strahlen | `math::screenRay(px, py, w, h, view, proj)`, `rayPlaneHit`, `raySphere`, `rayBox`, `worldToScreen` |
| Kleinkram | `rad deg lerp smoothstep remap moveTowards wrapAngle clamp01` |
| Kamera/Maus | `app.view()`, `app.projection()`, `app.mouseRay()` (z.B. `math::rayPlaneHit(app.mouseRay(), {0,0,0}, {0,1,0})` = Punkt auf dem Boden unter der Maus) |


## Doku
- [Architektur](docs/ARCHITEKTUR.md) – Schichten, Frame-Ablauf, Lebensdauer von Zeigern
- [Dateiformate](docs/FORMATE.md) – `.mat`, `.scene`, `.part`, `input.ini`, `theme.ini`, Shader
- [Erstes Spiel in 30 Minuten](docs/ERSTES_SPIEL.md)

## Regeln, die man kennen sollte
- **Frame-Ablauf:** `app.frame()` -> `draw*`/`box`/`shape` stellen in eine Liste -> gezeichnet wird beim naechsten `frame()` (oder bei `ui.end()`). Die Liste haelt Zeiger auf Ressourcen.
- **`app.reload()`** verwirft deshalb die in diesem Frame schon gezeichneten Objekte (ein Frame ohne sie) und laedt dann neu. Am besten gleich am Frame-Anfang aufrufen.
- **Post-Shader** (`bloom`, `fxaa`, eigene `post.passes`) laedt F5 ebenfalls neu; ein kaputter Post-Shader schaltet nur die Nachbearbeitung ab (Log), F5 versucht es erneut.
- **Szenen:** Abschnitte heissen `typ` oder `typ name` (Leerzeichen). `SceneFile::load` setzt die Umgebung zurueck; `load(app, name, false)` startet keine Sounds.
- **Jolt-Physik** ist standardmaessig aus (erster Configure dauert Minuten): `cmake -S . -B build -DENGINE_PHYSICS3D=ON`.
- **Netz (Arena):** Der Host verwirft Pakete ueber 1200 Byte, mehr als ca. 200 Pakete/s je Peer und Eingaben mit NaN/Inf-Winkeln; Spielernamen werden auf druckbare Zeichen (max. 24) gekuerzt.
