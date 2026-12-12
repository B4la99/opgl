# Mein Spiel (Vorlage)
1. Diesen Ordner irgendwohin kopieren (nicht in die Engine).
2. In `CMakeLists.txt` den Pfad `ENGINE_DIR` auf deinen opgl-Ordner setzen (der mit `glad/`).
3. `cmake -S . -B build` und `cmake --build build --config Release`
4. Im Spiel-Ordner starten: `build\Release\mein_spiel.exe`

Eigene Dateien liegen unter `assets/base/` (gleiche Namen ueberschreiben die der Engine), z.B. `scenes/`, `textures/`, `materials/`.
