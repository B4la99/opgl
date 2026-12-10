#include "renderer/GpuMesh.h"

#include <cmath>

#include <cstddef>
#include <utility>

GpuMesh::GpuMesh(const std::vector<ModelVertex>& vertices, const std::vector<uint32_t>& indices)
    : count_(static_cast<GLsizei>(indices.size())) {
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(ModelVertex)), vertices.data(),
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(uint32_t)), indices.data(),
                 GL_STATIC_DRAW);

    const GLsizei stride = sizeof(ModelVertex);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(ModelVertex, position)));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(ModelVertex, normal)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(ModelVertex, uv)));
    glEnableVertexAttribArray(2);
    glVertexAttribIPointer(3, 4, GL_UNSIGNED_BYTE, stride, reinterpret_cast<const void*>(offsetof(ModelVertex, joints)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(ModelVertex, weights)));
    glEnableVertexAttribArray(4);

    glBindVertexArray(0);
}

GpuMesh::~GpuMesh() {
    release();
}

GpuMesh::GpuMesh(GpuMesh&& o) noexcept
    : vao_(std::exchange(o.vao_, 0)), vbo_(std::exchange(o.vbo_, 0)), ebo_(std::exchange(o.ebo_, 0)),
      count_(std::exchange(o.count_, 0)) {}

GpuMesh& GpuMesh::operator=(GpuMesh&& o) noexcept {
    if (this != &o) {
        release();
        vao_ = std::exchange(o.vao_, 0);
        vbo_ = std::exchange(o.vbo_, 0);
        ebo_ = std::exchange(o.ebo_, 0);
        count_ = std::exchange(o.count_, 0);
    }
    return *this;
}

void GpuMesh::release() {
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    vao_ = vbo_ = ebo_ = 0;
    count_ = 0;
}

void GpuMesh::draw() const {
    glBindVertexArray(vao_);
    glDrawElements(GL_TRIANGLES, count_, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

MeshData makeUnitCube() {
    MeshData m;
    m.name = "unit_cube";
    struct Face {
        glm::vec3 n, u, v;  // Normale und zwei Achsen, so dass u x v = n (gegen den Uhrzeigersinn von aussen)
    };
    const Face faces[6] = {
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},   {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}, {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
        {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},  {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},  {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
    };
    for (const Face& f : faces) {
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        const glm::vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        const glm::vec2 corners[4] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (int i = 0; i < 4; ++i) {
            ModelVertex v;
            v.position = (f.n + f.u * corners[i].x + f.v * corners[i].y) * 0.5f;
            v.normal = f.n;
            v.uv = uvs[i];
            m.vertices.push_back(v);
        }
        const uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
        for (uint32_t i : idx) m.indices.push_back(base + i);
    }
    return m;
}

MeshData makeUnitQuad() {
    MeshData m;
    m.name = "unit_quad";
    const glm::vec2 p[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (const glm::vec2& c : p) {
        ModelVertex v;
        v.position = glm::vec3(c, 0.0f);
        v.uv = c;
        m.vertices.push_back(v);
    }
    m.indices = {0, 1, 2, 0, 2, 3};
    return m;
}

MeshData makeUnitSphere(int segments, int rings) {
    MeshData m;
    m.name = "sphere";
    for (int r = 0; r <= rings; ++r) {
        const float v = static_cast<float>(r) / static_cast<float>(rings);
        const float phi = v * 3.14159265f;
        for (int s = 0; s <= segments; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(segments);
            const float theta = u * 6.2831853f;
            const glm::vec3 n(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
            ModelVertex vtx;
            vtx.position = n * 0.5f;
            vtx.normal = n;
            vtx.uv = glm::vec2(u, v);
            m.vertices.push_back(vtx);
        }
    }
    const uint32_t stride = static_cast<uint32_t>(segments + 1);
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < segments; ++s) {
            const uint32_t a = static_cast<uint32_t>(r) * stride + static_cast<uint32_t>(s);
            const uint32_t b = a + stride;
            m.indices.insert(m.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
    return m;
}
