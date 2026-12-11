#pragma once
// Alles zu Vektoren, Matrizen und Strahlen an einer Stelle. Ein Include genuegt:  #include "core/Math.h"  (oder Engine.h)
//
//   Typen      Vec2 Vec3 Vec4 Mat3 Mat4 Quat
//   Transform  Transform::at(p).yaw(a).size(2)         (core/Transform.h, hier mit eingebunden)
//   Matrizen   math::perspective / ortho / lookAt / compose / decompose / point / dir
//   Culling    math::Frustum::fromViewProj(vp).sphereVisible / boxVisible
//   Strahlen   math::screenRay(px, py, w, h, view, proj),  rayPlane, raySphere, rayBox,  worldToScreen
//   Kleinkram  math::rad / deg / lerp / smoothstep / remap / moveTowards / wrapAngle
//
// Konventionen (gelten ueberall in der Engine): rechtshaendig, +y oben, Blick standardmaessig nach -z,
// Winkel in Radiant, Matrizen spaltenweise (glm), Euler-Reihenfolge der Transform: erst z (Roll), dann x (Pitch), dann y (Yaw).

#include "core/Transform.h"

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

using Vec2 = glm::vec2;
using Vec3 = glm::vec3;
using Vec4 = glm::vec4;
using Mat3 = glm::mat3;
using Mat4 = glm::mat4;
using Quat = glm::quat;

namespace math {

constexpr float pi = 3.14159265358979f;
constexpr float tau = 2.0f * pi;

inline float rad(float degrees) { return degrees * (pi / 180.0f); }
inline float deg(float radians) { return radians * (180.0f / pi); }

// ---- Kleinkram ----
template <class T>
T lerp(const T& a, const T& b, float t) { return a + (b - a) * t; }
inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float smoothstep(float a, float b, float v) {
    const float t = clamp01((v - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float remap(float v, float a0, float a1, float b0, float b1) { return b0 + (v - a0) / (a1 - a0) * (b1 - b0); }
inline float moveTowards(float cur, float target, float maxDelta) {
    return std::fabs(target - cur) <= maxDelta ? target : cur + (target > cur ? maxDelta : -maxDelta);
}
inline float wrapAngle(float a) {  // -pi .. pi
    a = std::fmod(a + pi, tau);
    if (a < 0.0f) a += tau;
    return a - pi;
}

// ---- Matrizen ----
inline Mat4 translation(const Vec3& v) { return glm::translate(Mat4(1.0f), v); }
inline Mat4 scaling(const Vec3& v) { return glm::scale(Mat4(1.0f), v); }
inline Mat4 rotationX(float a) { return glm::rotate(Mat4(1.0f), a, Vec3(1, 0, 0)); }
inline Mat4 rotationY(float a) { return glm::rotate(Mat4(1.0f), a, Vec3(0, 1, 0)); }
inline Mat4 rotationZ(float a) { return glm::rotate(Mat4(1.0f), a, Vec3(0, 0, 1)); }
inline Mat4 compose(const Vec3& position, const Vec3& euler = Vec3(0.0f), const Vec3& scale = Vec3(1.0f)) {
    Transform t;
    t.position = position;
    t.rotation = euler;
    t.scale = scale;
    return t.matrix();
}
// Gegenstueck zu compose (ohne Scherung); Euler wie bei Transform. Bei Pitch = +-90 Grad mehrdeutig.
inline Transform decompose(const Mat4& m) {
    Transform t;
    t.position = Vec3(m[3]);
    t.scale = {glm::length(Vec3(m[0])), glm::length(Vec3(m[1])), glm::length(Vec3(m[2]))};
    const Vec3 c0 = t.scale.x > 0 ? Vec3(m[0]) / t.scale.x : Vec3(1, 0, 0);
    const Vec3 c1 = t.scale.y > 0 ? Vec3(m[1]) / t.scale.y : Vec3(0, 1, 0);
    const Vec3 c2 = t.scale.z > 0 ? Vec3(m[2]) / t.scale.z : Vec3(0, 0, 1);
    t.rotation.x = std::asin(std::clamp(-c2.y, -1.0f, 1.0f));
    t.rotation.y = std::atan2(c2.x, c2.z);
    t.rotation.z = std::atan2(c0.y, c1.y);
    return t;
}
inline Mat4 perspective(float fovDegrees, float aspect, float nearPlane = 0.1f, float farPlane = 500.0f) {
    return glm::perspective(rad(fovDegrees), aspect, nearPlane, farPlane);
}
inline Mat4 ortho(float left, float right, float bottom, float top, float nearPlane = -1.0f, float farPlane = 1.0f) {
    return glm::ortho(left, right, bottom, top, nearPlane, farPlane);
}
inline Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up = Vec3(0, 1, 0)) { return glm::lookAt(eye, target, up); }

inline Vec3 point(const Mat4& m, const Vec3& p) { return Vec3(m * Vec4(p, 1.0f)); }  // Punkt transformieren (mit Verschiebung)
inline Vec3 dir(const Mat4& m, const Vec3& d) { return Vec3(m * Vec4(d, 0.0f)); }     // Richtung transformieren (ohne)

// ---- Strahlen ----
struct Ray {
    Vec3 origin{0.0f};
    Vec3 dir{0.0f, 0.0f, -1.0f};  // normiert
    Vec3 at(float t) const { return origin + dir * t; }
};

// Strahl durch einen Bildschirmpunkt. px/py und w/h in derselben Einheit (z.B. Fenster-Einheiten), y waechst nach unten.
inline Ray screenRay(float px, float py, float w, float h, const Mat4& view, const Mat4& proj) {
    const Vec2 ndc(2.0f * px / w - 1.0f, 1.0f - 2.0f * py / h);
    const Mat4 inv = glm::inverse(proj * view);
    Vec4 a = inv * Vec4(ndc, -1.0f, 1.0f), b = inv * Vec4(ndc, 1.0f, 1.0f);
    const Vec3 n = Vec3(a) / a.w, f = Vec3(b) / b.w;
    const bool persp = proj[2][3] != 0.0f;  // Perspektive: Strahl startet in der Kamera, sonst auf der Nahebene
    return {persp ? Vec3(glm::inverse(view)[3]) : n, glm::normalize(f - n)};
}

// Schnitt mit einer Ebene (Punkt + Normale). t = Abstand entlang des Strahls (> 0 = vor dem Ursprung).
inline bool rayPlane(const Ray& r, const Vec3& point, const Vec3& normal, float& t) {
    const float d = glm::dot(normal, r.dir);
    if (std::fabs(d) < 1e-7f) return false;
    t = glm::dot(point - r.origin, normal) / d;
    return t >= 0.0f;
}
inline std::optional<Vec3> rayPlaneHit(const Ray& r, const Vec3& point, const Vec3& normal) {
    float t;
    if (!rayPlane(r, point, normal, t)) return std::nullopt;
    return r.at(t);
}
inline bool raySphere(const Ray& r, const Vec3& center, float radius, float& t) {
    const Vec3 oc = r.origin - center;
    const float b = glm::dot(oc, r.dir), c = glm::dot(oc, oc) - radius * radius, disc = b * b - c;
    if (disc < 0.0f) return false;
    const float s = std::sqrt(disc);
    t = -b - s >= 0.0f ? -b - s : -b + s;
    return t >= 0.0f;
}
inline bool rayBox(const Ray& r, const Vec3& boxMin, const Vec3& boxMax, float& t) {  // achsenparallel
    float t0 = 0.0f, t1 = 1e30f;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(r.dir[i]) < 1e-9f) {
            if (r.origin[i] < boxMin[i] || r.origin[i] > boxMax[i]) return false;
            continue;
        }
        float a = (boxMin[i] - r.origin[i]) / r.dir[i], b = (boxMax[i] - r.origin[i]) / r.dir[i];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        if (t0 > t1) return false;
    }
    t = t0;
    return true;
}

// Weltpunkt -> Bildschirm (gleiche Einheit wie w/h, y nach unten). visible = false hinter der Kamera.
inline Vec2 worldToScreen(const Vec3& p, const Mat4& viewProj, float w, float h, bool* visible = nullptr) {
    const Vec4 c = viewProj * Vec4(p, 1.0f);
    if (visible) *visible = c.w > 0.0f;
    const Vec2 ndc = Vec2(c) / (c.w != 0.0f ? c.w : 1.0f);
    return {(ndc.x * 0.5f + 0.5f) * w, (1.0f - (ndc.y * 0.5f + 0.5f)) * h};
}

// Sichtpyramide aus Projektion*Ansicht (Gribb/Hartmann). Fuer Culling: Kugel/Box ausserhalb -> nicht zeichnen.
struct Frustum {
    Vec4 planes[6];  // xyz = nach innen zeigende Normale, w = Abstand; Punkt p innen, wenn dot(n,p)+w >= 0

    static Frustum fromViewProj(const Mat4& m) {
        Frustum f;
        const Vec4 r0(m[0][0], m[1][0], m[2][0], m[3][0]), r1(m[0][1], m[1][1], m[2][1], m[3][1]),
            r2(m[0][2], m[1][2], m[2][2], m[3][2]), r3(m[0][3], m[1][3], m[2][3], m[3][3]);
        f.planes[0] = r3 + r0;  // links
        f.planes[1] = r3 - r0;  // rechts
        f.planes[2] = r3 + r1;  // unten
        f.planes[3] = r3 - r1;  // oben
        f.planes[4] = r3 + r2;  // nah
        f.planes[5] = r3 - r2;  // fern
        for (Vec4& p : f.planes) {
            const float l = glm::length(Vec3(p));
            if (l > 1e-12f) p /= l;
        }
        return f;
    }
    bool sphereVisible(const Vec3& c, float radius) const {
        for (const Vec4& p : planes)
            if (glm::dot(Vec3(p), c) + p.w < -radius) return false;
        return true;
    }
    bool boxVisible(const Vec3& mn, const Vec3& mx) const {
        for (const Vec4& p : planes) {
            const Vec3 v(p.x >= 0 ? mx.x : mn.x, p.y >= 0 ? mx.y : mn.y, p.z >= 0 ? mx.z : mn.z);  // Ecke in Richtung der Normale
            if (glm::dot(Vec3(p), v) + p.w < 0.0f) return false;
        }
        return true;
    }
};

}  // namespace math
