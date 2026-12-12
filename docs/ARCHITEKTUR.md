# Architektur

## Schichten

Jedes Modul ist eine eigene statische Bibliothek (`engine/<name>/`). Eine Schicht kennt nur die darunter:

```
core ──► resources ──► physics / physics3d / net
              │
              └──► window ──► renderer ──► ui
                        │          │
                        └──► audio ┴──► app  (App, FlyCamera, SceneFile)
```

| Modul | Inhalt | Braucht OpenGL/SDL? |
|---|---|---|
| `core` | Log, Config (INI), Bytes, ECS, Math/Transform, Partikel-Simulation | nein |
| `resources` | AssetFiles (Packs), Model (glTF), Animator, Material, Shapes, ShaderSource | nein |
| `physics` / `physics3d` | AABB-Kollision / Jolt-Wrapper (optional) | nein |
| `net` | ENet-Transport, Loopback fuer Tests | nein |
| `window` | SDL-Fenster, Input, Actions (Tasten aus `input.ini`) | SDL |
| `renderer` | Shader, Texture, GpuMesh, Renderer (PBR, Schatten, Post), Resources (GPU-Cache) | OpenGL |
| `ui` | Immediate-Mode-UI, Font | OpenGL |
| `audio` | Mixer (CPU), Audio (SDL-Stream, WAV/OGG) | SDL |
| `app` | `App` (alles zusammen), `FlyCamera`, `SceneFile` | alles |

`Engine.h` bindet alles ein. Wer nur einen Teil braucht, linkt nur das Modul (z. B. `engine_core` fuer Server).
Regel: **Spiellogik gehoert nie in `engine/`**; sie liegt im Spiel (`examples/<spiel>/`) und sollte ohne OpenGL testbar bleiben (Beispiel: `examples/dome/Dome.h`).

## Frame-Ablauf

```
while (app.frame()) {       // 1. vorigen Frame abschliessen: flush() + swap, dann Eingabe, Zeit, Kamera
    app.box(...); app.shape(...); app.model(...);   // 2. nur in eine Liste eintragen (nichts wird gezeichnet)
    ui.begin(); ...; ui.end();                      // 3. UI: end() loest den Flush aus und zeichnet das HUD obendrauf
}
```

`Renderer::flush()` macht: Schatten-Pass → (HDR-Ziel) → Himmel → undurchsichtige Objekte (nach Material gruppiert) →
durchsichtige (weit nach nah) → Partikel → Nachbearbeitung (Bloom, Tonemapping, Vignette, eigene Passes, FXAA).
`drawCallback(fn)` fuehrt eigenes OpenGL in der undurchsichtigen Phase aus und ist eine Reihenfolge-Grenze.

## Lebensdauer von Zeigern

- Die Zeichenliste haelt rohe Zeiger auf `Material`, `Texture`, `GpuMesh` aus `Resources`.
- `Resources::clear()` (F5, `app.reload()`) gibt diese frei. Deshalb ruft `App::reload()` vorher `Renderer::dropQueued()` auf:
  schon gezeichnete Objekte dieses Frames entfallen (ein Frame lang), danach ist alles gueltig.
- Eigene Objekte, die Ressourcen-Zeiger ueber mehrere Frames behalten, muessen sie nach einem Reload neu holen
  (`ParticleSystem` kopiert seine Konfiguration und ist deshalb sicher).

## Daten statt Code

Shader, Materialien, Szenen, Partikel, Sounds, Schrift, Theme und Tasten sind Dateien. `AssetFiles` legt Ordner uebereinander:
`assets/base` zuerst, dann `packs/<name>/` in Alphabet-Reihenfolge (spaeter gewinnt); Ordner mit `_` oder `.` am Anfang sind aus.
Formate: siehe [FORMATE.md](FORMATE.md).

## Koordinaten (gilt ueberall)

Rechtshaendig, +y oben, Standard-Blick nach -z, Winkel in Radiant, Matrizen spaltenweise (glm).
Mehr dazu in `engine/core/Math.h`.

## Netz (Arena-Beispiel)

Host-autoritativ: Clients senden Eingaben (`InputCmd`), der Host simuliert mit festem Zeitschritt (`kDt`) und sendet Snapshots.
Client: Vorhersage + Abgleich (die bestaetigten Eingaben fallen weg, der Rest wird auf den Host-Zustand neu abgespielt) und
Interpolation fremder Spieler. Der Host verwirft zu grosse Pakete, Paketfluten und Eingaben mit NaN/Inf.

## Tests

- `engine_tests` (ohne OpenGL): Mixer, Audio-Decode, Material/Partikel-Parser, Shapes, Math, Shader-Quelltext, Physik, Dome-Logik.
- `tests` (Arena): Simulation, Netz, Assets.
- CI (`.github/workflows/ci.yml`): Windows + Linux bauen und testen; Linux validiert die Shader mit glslang und rendert
  mit Software-OpenGL Bilder (`--shot`).
