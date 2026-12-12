#pragma once
// Fertige Formen als CPU-Geometrie. Alle passen in eine Box von -0.5 .. 0.5 (Hoehe immer y), du skalierst sie mit der Transform.
//   Cube, Sphere (Durchmesser 1), Cylinder, Cone, Pyramid, Capsule, Torus: geschlossene Koerper
//   Plane (XZ, Normale +y), Quad (XY, Normale +z), Triangle (XY, Normale +z): flach, besser doppelseitig zeichnen

#include "resources/Model.h"

#include <string>

enum class Shape { Cube, Sphere, Cylinder, Cone, Pyramid, Capsule, Torus, Plane, Quad, Triangle };

MeshData makeShape(Shape shape, int detail = 32);  // detail = Segmente rund herum
MeshData makeUnitCube();
MeshData makeUnitSphere(int segments = 32, int rings = 16);
const char* shapeName(Shape shape);
bool shapeFromName(const std::string& name, Shape& out);  // "cone" -> Shape::Cone
inline bool shapeIsFlat(Shape s) { return s == Shape::Plane || s == Shape::Quad || s == Shape::Triangle; }
