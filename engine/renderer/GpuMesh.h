#pragma once

#include "resources/Model.h"
#include "resources/Shapes.h"

#include <glad/gl.h>

#include <vector>

// Geometrie auf der GPU. Attribute: 0 Position, 1 Normale, 2 UV, 3 Gelenke (uvec4), 4 Gewichte.
class GpuMesh {
public:
    GpuMesh(const std::vector<ModelVertex>& vertices, const std::vector<uint32_t>& indices);
    ~GpuMesh();

    GpuMesh(const GpuMesh&) = delete;
    GpuMesh& operator=(const GpuMesh&) = delete;
    GpuMesh(GpuMesh&& other) noexcept;
    GpuMesh& operator=(GpuMesh&& other) noexcept;

    void draw() const;

private:
    void release();

    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint ebo_ = 0;
    GLsizei count_ = 0;
};

// Quadrat (0..1) in der XY-Ebene, fuer HUD-Rechtecke
MeshData makeUnitQuad();
