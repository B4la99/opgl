#include "renderer/GpuMesh.h"

#include <cmath>

#include <cstddef>
#include <utility>

GpuMesh::GpuMesh(const std::vector<ModelVertex>& vertices, const std::vector<uint32_t>& indices)
    : count_(static_cast<GLsizei>(indices.size())) {
    if (!vertices.empty()) {
        glm::vec3 mn = vertices[0].position, mx = mn;
        for (const ModelVertex& v : vertices) {
            mn = glm::min(mn, v.position);
            mx = glm::max(mx, v.position);
        }
        boundsCenter_ = (mn + mx) * 0.5f;
        boundsRadius_ = glm::length(mx - mn) * 0.5f;
    }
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
      count_(std::exchange(o.count_, 0)), boundsCenter_(o.boundsCenter_), boundsRadius_(o.boundsRadius_) {}

GpuMesh& GpuMesh::operator=(GpuMesh&& o) noexcept {
    if (this != &o) {
        release();
        vao_ = std::exchange(o.vao_, 0);
        vbo_ = std::exchange(o.vbo_, 0);
        ebo_ = std::exchange(o.ebo_, 0);
        count_ = std::exchange(o.count_, 0);
        boundsCenter_ = o.boundsCenter_;
        boundsRadius_ = o.boundsRadius_;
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

void GpuMesh::drawInstanced(GLuint instanceVbo, int count) const {
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo);
    for (GLuint i = 0; i < 4; ++i) {
        glEnableVertexAttribArray(5 + i);
        glVertexAttribPointer(5 + i, 4, GL_FLOAT, GL_FALSE, sizeof(float) * 16, reinterpret_cast<const void*>(sizeof(float) * 4 * i));
        glVertexAttribDivisor(5 + i, 1);
    }
    glDrawElementsInstanced(GL_TRIANGLES, count_, GL_UNSIGNED_INT, nullptr, count);
    for (GLuint i = 0; i < 4; ++i) {
        glVertexAttribDivisor(5 + i, 0);
        glDisableVertexAttribArray(5 + i);
    }
    glBindVertexArray(0);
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
