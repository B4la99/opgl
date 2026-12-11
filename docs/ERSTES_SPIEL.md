# Erstes Spiel in 30 Minuten

Voraussetzung: das Projekt baut (`cmake -S . -B build` und `cmake --build build --config Release`), Start immer im Projektordner.

## 1. Leere Leinwand (5 Min)

Kopiere `examples/hello/main.cpp` nach `examples/meinspiel/main.cpp` und lege in `CMakeLists.txt` ein Ziel an:

```cmake
add_executable(meinspiel examples/meinspiel/main.cpp)
target_link_libraries(meinspiel PRIVATE engine)
```

## 2. Etwas sehen (5 Min)

Im Frame-Loop: `app.box(...)`, `app.sphere(...)`, `app.shape(Shape::Cone, Transform::at({0,1,0}).yaw(app.time()), "toon")`.
Material wechseln = Namen aus `materials/` angeben. Eigenes Material: `.mat` kopieren und aendern (siehe FORMATE.md); F5 laedt neu.

## 3. Licht und Look (5 Min)

```cpp
app.renderer().setLights({Light::sun({-0.4f, -1, -0.3f}, {1, 0.95f, 0.85f}, 3.0f, true)});
app.renderer().post.enabled = true;   // Bloom + FXAA
```

## 4. Eingabe ohne feste Tasten (5 Min)

Neue Aktion in `assets/base/config/input.ini` (oder besser in deinem Pack: `packs/meinspiel/config/input.ini`):
`jump = Space`. Im Code `if (app.pressed("jump")) ...`. Spieler koennen so umbelegen, ohne dass du etwas neu baust.

## 5. Ton und Effekte (5 Min)

`app.audio().play("coin")`, Musik `app.audio().music("music", 0.3f)`. Partikel: `ParticleSystem fx(*app.resources().particles("sparks"));`
`fx.burst(30);` und pro Frame `fx.update(app.dt()); app.renderer().drawParticles(fx);` (Zeiger vorher auf nullptr pruefen).

## 6. Logik sauber halten (5 Min)

Lege die Spielregeln in eine eigene Header-Datei ohne OpenGL (Vorbild: `examples/dome/Dome.h`) und teste sie in `tests/`.
`main.cpp` liest nur Eingaben, ruft die Logik und zeichnet. Dann bleibt das Spiel leicht zu aendern und zu testen.

## Weiter

- Szenen aus Dateien: `SceneFile scene; scene.load(app, "demo"); ... scene.draw(app);`
- Eigene Shader: `shaders/<name>.frag` + `materials/<name>.mat` (`shader = <name>`).
- Mod-Faehigkeit: Dateien in `packs/<name>/` ueberschreiben alles aus `assets/base`.
