#pragma once
// GLSL-Quelltext aus shaders/<datei> mit aufgeloesten `#include "x.glsl"` (relativ zu shaders/, Packs ueberschreiben).
// Kein OpenGL noetig, damit testbar. Zyklen und zu tiefe Verschachtelung (> 8) sind ein Fehler.

#include "resources/AssetFiles.h"

#include <string>

bool expandShaderSource(const AssetFiles& assets, const std::string& file, std::string& out, std::string& error);
