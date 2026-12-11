# Dateiformate

Alle Dateien sind Text (INI-artig: `[abschnitt]`, `schluessel = wert`, Kommentare mit `;` oder `#`). Zahlenlisten mit Komma.
Ein Pack ueberschreibt eine Datei, indem es sie unter demselben Pfad ablegt (`packs/mein/materials/metal.mat`).

## `materials/<name>.mat`

```ini
[material]
shader = pbr            ; shaders/<name>.vert/.frag (Standard: pbr)
cull = back             ; back | front | none
blend = off             ; off | alpha | add
depth_write = true
depth_test = true
shadow = true           ; wirft Schatten
wireframe = false       ; nur Kanten
color = 1, 0.5, 0.2     ; sRGB, optional 4. Zahl = Alpha
metallic = 0
roughness = 0.8
emissive = 0, 0, 0
normal_scale = 1

[textures]              ; Name der Datei in textures/ (ohne Endung)
albedo = crate
normal = crate_n        ; auch: orm, emissive
noise = rauschen        ; eigene Namen: Sampler u_noise (maximal 2 eigene)

[params]                ; Uniforms u_<name> (1 bis 4 Zahlen -> float, vec2, vec3, vec4)
scale = 8
color_a = 0.9, 0.9, 0.9
```

Mitgeliefert: `default`, `unlit`, `metal`, `glass`, `toon`, `crate`, `normals`, `checker`, `gradient`, `hologram`, `wireframe`.

## `shaders/<name>.vert` / `.frag`

GLSL 330 core. `#include "datei.glsl"` (relativ zu `shaders/`, Zeile beginnt mit `#include`). Eine `.vert`, die nur
`#include "pbr.vert"` enthaelt, uebernimmt den Standard-Vertex-Shader. Vom Renderer gesetzte Uniforms (u. a.): `uModel`, `uViewProj`,
`uNormalMat`, `uColor`, `uCamPos`, `uTonemap`, Lichter `uLight*[i]`, Texturen `u_albedo/u_normal/u_orm/u_emissive`.
Post-Shader (`renderer.post.passes`): `.vert` = `#include "fullscreen.vert"`, Uniforms `uTex`, `uTexel`, `uTime`, eigene `u_<name>`.

## `scenes/<name>.scene`

Abschnitte heissen `typ` oder `typ name` (mit Leerzeichen).

| Abschnitt | Schluessel |
|---|---|
| `[env]` | `sky` (gradient/color/cube), `sky_color`, `sky_top`, `sky_horizon`, `sky_ground`, `cubemap`, `ambient`, `exposure`, `fog`, `fog_color`, `tonemap` |
| `[post]` | `enabled`, `bloom`, `bloom_threshold`, `bloom_strength`, `vignette`, `fxaa` |
| `[camera]` | `pos`, `look_at`, `fov` |
| `[light name]` | `type` (directional/point/spot), `color`, `intensity`, `pos`, `dir`, `range`, `inner`, `outer`, `shadow` |
| `[box name]` | `pos`, `size`, `texture`, `color`, `uv`, `material` |
| `[sphere name]` | `pos`, `diameter`, `material`, `color` |
| `[model name]` | `file`, `pos`, `yaw` (Grad), `scale`, `clip`, `material` |
| `[particles name]` | `effect`, `pos` |
| `[sound name]` | `file`, `pos`, `volume` |

## `particles/<name>.part`

```ini
[particles]
blend = add          ; add | alpha
texture =            ; optional
max = 200            ; 1 bis 20000
rate = 70            ; pro Sekunde
lifetime = 0.5, 1.0  ; min, max (Sekunden)
speed = 0.8, 1.6
direction = 0, 1, 0
spread = 18          ; Kegel in Grad (0 bis 180)
radius = 0.12        ; Startradius der Quelle
gravity = 0, 1.2, 0
drag = 0
size = 0.55, 0.05    ; Start, Ende
color_start = 1.0, 0.55, 0.15, 0.5   ; r, g, b, a
color_end = 0.9, 0.1, 0.0, 0.0
```

## `config/input.ini`

```ini
[actions]
forward = W, Up          ; Namen wie SDL (SDL_GetScancodeName), Maus: Mouse1 links, Mouse2 Mitte, Mouse3 rechts
primary = Mouse1
```
Der Code kennt nur die Aktionsnamen: `app.down("forward")`, `app.pressed("primary")`.

## `config/theme.ini`

`[theme]`: `font` (Datei in `fonts/`), `font_size`, `padding`, `spacing`, `row_height`, Farben (`r, g, b, a`):
`text`, `text_dim`, `panel`, `panel_title`, `widget`, `widget_hover`, `widget_active`, `accent`.

## Modelle, Texturen, Sounds

- `models/*.glb|gltf`: glTF 2.0 (Skelett-Animation, PBR-Materialien werden uebernommen).
- `textures/*.png`: sRGB fuer Albedo/Emissive, linear fuer Normal/ORM. Himmel-Cubemap: `<name>_px/nx/py/ny/pz/nz.png`.
- `sounds/*.wav|ogg`, Musik: `app.audio().music("name")`.
