#include "resources/Shapes.h"

#include <cmath>

namespace {
constexpr float kPi = 3.14159265f;

struct Ring {
    float r, y, nr, ny, v;  // Radius, Hoehe, Normale (radial, y), UV-v
};

// Rotationskoerper: Ringe von oben nach unten
void lathe(MeshData& m, const std::vector<Ring>& rings, int seg) {
    const uint32_t base = static_cast<uint32_t>(m.vertices.size());
    for (const Ring& rg : rings)
        for (int s = 0; s <= seg; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(seg), th = u * 2.0f * kPi;
            ModelVertex v;
            v.position = {rg.r * std::cos(th), rg.y, rg.r * std::sin(th)};
            const glm::vec3 n(rg.nr * std::cos(th), rg.ny, rg.nr * std::sin(th));
            v.normal = glm::length(n) > 0.0f ? glm::normalize(n) : glm::vec3(0, 1, 0);
            v.uv = {u, rg.v};
            m.vertices.push_back(v);
        }
    const uint32_t stride = static_cast<uint32_t>(seg + 1);
    for (size_t r = 0; r + 1 < rings.size(); ++r)
        for (int s = 0; s < seg; ++s) {
            const uint32_t a = base + static_cast<uint32_t>(r) * stride + static_cast<uint32_t>(s), b = a + stride;
            m.indices.insert(m.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
}

void cap(MeshData& m, float y, float radius, bool up, int seg) {
    const uint32_t c = static_cast<uint32_t>(m.vertices.size());
    ModelVertex cv;
    cv.position = {0, y, 0};
    cv.normal = {0, up ? 1.0f : -1.0f, 0};
    cv.uv = {0.5f, 0.5f};
    m.vertices.push_back(cv);
    for (int s = 0; s <= seg; ++s) {
        const float th = static_cast<float>(s) / static_cast<float>(seg) * 2.0f * kPi;
        ModelVertex v;
        v.position = {radius * std::cos(th), y, radius * std::sin(th)};
        v.normal = cv.normal;
        v.uv = {0.5f + 0.5f * std::cos(th), 0.5f + 0.5f * std::sin(th)};
        m.vertices.push_back(v);
    }
    for (int s = 0; s < seg; ++s) {
        const uint32_t a = c + 1 + static_cast<uint32_t>(s);
        if (up) m.indices.insert(m.indices.end(), {c, a + 1, a});
        else m.indices.insert(m.indices.end(), {c, a, a + 1});
    }
}

void flatTri(MeshData& m, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec2& ua, const glm::vec2& ub,
             const glm::vec2& uc) {
    const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
    const uint32_t base = static_cast<uint32_t>(m.vertices.size());
    const glm::vec3 p[3] = {a, b, c};
    const glm::vec2 uv[3] = {ua, ub, uc};
    for (int i = 0; i < 3; ++i) {
        ModelVertex v;
        v.position = p[i];
        v.normal = n;
        v.uv = uv[i];
        m.vertices.push_back(v);
        m.indices.push_back(base + static_cast<uint32_t>(i));
    }
}
}  // namespace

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

const char* shapeName(Shape s) {
    switch (s) {
        case Shape::Cube: return "cube";
        case Shape::Sphere: return "sphere";
        case Shape::Cylinder: return "cylinder";
        case Shape::Cone: return "cone";
        case Shape::Pyramid: return "pyramid";
        case Shape::Capsule: return "capsule";
        case Shape::Torus: return "torus";
        case Shape::Plane: return "plane";
        case Shape::Quad: return "quad";
        case Shape::Triangle: return "triangle";
    }
    return "?";
}

bool shapeFromName(const std::string& name, Shape& out) {
    for (int i = 0; i <= static_cast<int>(Shape::Triangle); ++i)
        if (name == shapeName(static_cast<Shape>(i))) {
            out = static_cast<Shape>(i);
            return true;
        }
    return false;
}

MeshData makeShape(Shape shape, int detail) {
    const int seg = std::max(detail, 3);
    MeshData m;
    m.name = shapeName(shape);
    switch (shape) {
        case Shape::Cube: return makeUnitCube();
        case Shape::Sphere: return makeUnitSphere(seg, std::max(seg / 2, 2));
        case Shape::Cylinder:
            lathe(m, {{0.5f, 0.5f, 1, 0, 0}, {0.5f, -0.5f, 1, 0, 1}}, seg);
            cap(m, 0.5f, 0.5f, true, seg);
            cap(m, -0.5f, 0.5f, false, seg);
            break;
        case Shape::Cone:
            lathe(m, {{0.0f, 0.5f, 1.0f, 0.5f, 0}, {0.5f, -0.5f, 1.0f, 0.5f, 1}}, seg);
            cap(m, -0.5f, 0.5f, false, seg);
            break;
        case Shape::Capsule: {  // Breite 0.5, Hoehe 1: Halbkugeln mit Radius 0.25 oben und unten
            std::vector<Ring> rings;
            const int steps = std::max(seg / 4, 2);
            for (int i = 0; i <= steps; ++i) {  // obere Halbkugel
                const float phi = static_cast<float>(i) / static_cast<float>(steps) * 0.5f * kPi;
                rings.push_back({0.25f * std::sin(phi), 0.25f + 0.25f * std::cos(phi), std::sin(phi), std::cos(phi), 0.0f});
            }
            for (int i = 0; i <= steps; ++i) {  // untere
                const float phi = 0.5f * kPi + static_cast<float>(i) / static_cast<float>(steps) * 0.5f * kPi;
                rings.push_back({0.25f * std::sin(phi), -0.25f + 0.25f * std::cos(phi), std::sin(phi), std::cos(phi), 1.0f});
            }
            for (size_t i = 0; i < rings.size(); ++i) rings[i].v = static_cast<float>(i) / static_cast<float>(rings.size() - 1);
            lathe(m, rings, seg);
            break;
        }
        case Shape::Pyramid: {
            const glm::vec3 t(0, 0.5f, 0), a(-0.5f, -0.5f, 0.5f), b(0.5f, -0.5f, 0.5f), c(0.5f, -0.5f, -0.5f), d(-0.5f, -0.5f, -0.5f);
            flatTri(m, a, b, t, {0, 0}, {1, 0}, {0.5f, 1});
            flatTri(m, b, c, t, {0, 0}, {1, 0}, {0.5f, 1});
            flatTri(m, c, d, t, {0, 0}, {1, 0}, {0.5f, 1});
            flatTri(m, d, a, t, {0, 0}, {1, 0}, {0.5f, 1});
            flatTri(m, a, d, c, {0, 0}, {0, 1}, {1, 1});
            flatTri(m, a, c, b, {0, 0}, {1, 1}, {1, 0});
            break;
        }
        case Shape::Torus: {  // Hauptradius 0.35, Rohrradius 0.15
            const int ring = seg, tube = std::max(seg / 2, 3);
            for (int i = 0; i <= ring; ++i)
                for (int j = 0; j <= tube; ++j) {
                    const float th = static_cast<float>(i) / static_cast<float>(ring) * 2.0f * kPi;
                    const float ph = static_cast<float>(j) / static_cast<float>(tube) * 2.0f * kPi;
                    ModelVertex v;
                    v.position = {(0.35f + 0.15f * std::cos(ph)) * std::cos(th), 0.15f * std::sin(ph), (0.35f + 0.15f * std::cos(ph)) * std::sin(th)};
                    v.normal = {std::cos(ph) * std::cos(th), std::sin(ph), std::cos(ph) * std::sin(th)};
                    v.uv = {static_cast<float>(i) / static_cast<float>(ring), static_cast<float>(j) / static_cast<float>(tube)};
                    m.vertices.push_back(v);
                }
            const uint32_t stride = static_cast<uint32_t>(tube + 1);
            for (int i = 0; i < ring; ++i)
                for (int j = 0; j < tube; ++j) {
                    const uint32_t a = static_cast<uint32_t>(i) * stride + static_cast<uint32_t>(j), b = a + stride;
                    m.indices.insert(m.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
                }
            break;
        }
        case Shape::Plane: {
            const glm::vec3 p[4] = {{-0.5f, 0, -0.5f}, {0.5f, 0, -0.5f}, {0.5f, 0, 0.5f}, {-0.5f, 0, 0.5f}};
            const glm::vec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (int i = 0; i < 4; ++i) {
                ModelVertex v;
                v.position = p[i];
                v.normal = {0, 1, 0};
                v.uv = uv[i];
                m.vertices.push_back(v);
            }
            m.indices = {0, 3, 2, 0, 2, 1};
            break;
        }
        case Shape::Quad: {
            const glm::vec2 c[4] = {{-0.5f, -0.5f}, {0.5f, -0.5f}, {0.5f, 0.5f}, {-0.5f, 0.5f}};
            for (const glm::vec2& q : c) {
                ModelVertex v;
                v.position = {q.x, q.y, 0};
                v.normal = {0, 0, 1};
                v.uv = q + glm::vec2(0.5f);
                m.vertices.push_back(v);
            }
            m.indices = {0, 1, 2, 0, 2, 3};
            break;
        }
        case Shape::Triangle:
            flatTri(m, {-0.5f, -0.5f, 0}, {0.5f, -0.5f, 0}, {0, 0.5f, 0}, {0, 0}, {1, 0}, {0.5f, 1});
            break;
    }
    return m;
}
