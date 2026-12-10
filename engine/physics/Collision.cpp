#include "physics/Collision.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr float kEps = 1e-3f;

bool overlap(const glm::vec3& c, const glm::vec3& h, const AABB& b) {
    return c.x - h.x < b.max.x && c.x + h.x > b.min.x && c.y - h.y < b.max.y && c.y + h.y > b.min.y &&
           c.z - h.z < b.max.z && c.z + h.z > b.min.z;
}

}  // namespace

bool rayAABB(const glm::vec3& o, const glm::vec3& d, const AABB& b, float maxT, float& tOut, glm::vec3* normal) {
    float tmin = 0.0f;
    float tmax = maxT;
    glm::vec3 n(0.0f);
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1e-8f) {
            if (o[i] < b.min[i] || o[i] > b.max[i]) return false;
            continue;
        }
        const float inv = 1.0f / d[i];
        float t1 = (b.min[i] - o[i]) * inv;
        float t2 = (b.max[i] - o[i]) * inv;
        float sign = -1.0f;
        if (t1 > t2) {
            std::swap(t1, t2);
            sign = 1.0f;
        }
        if (t1 > tmin) {
            tmin = t1;
            n = glm::vec3(0.0f);
            n[i] = sign;
        }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    tOut = tmin;
    if (normal) *normal = n;
    return true;
}

bool StaticWorld::raycast(const glm::vec3& origin, const glm::vec3& dir, float maxT, RayHit& hit) const {
    bool found = false;
    float best = maxT;
    for (size_t i = 0; i < boxes.size(); ++i) {
        float t = 0.0f;
        glm::vec3 n(0.0f);
        if (rayAABB(origin, dir, boxes[i], best, t, &n) && t <= best) {
            best = t;
            hit.t = t;
            hit.normal = n;
            hit.box = static_cast<int>(i);
            found = true;
        }
    }
    return found;
}

bool StaticWorld::overlaps(const AABB& box) const {
    const glm::vec3 c = box.center();
    const glm::vec3 h = box.half();
    for (const AABB& b : boxes)
        if (overlap(c, h, b)) return true;
    return false;
}

MoveResult StaticWorld::move(glm::vec3& c, const glm::vec3& h, const glm::vec3& delta) const {
    MoveResult r;

    const float maxd = std::max({std::fabs(delta.x), std::fabs(delta.y), std::fabs(delta.z)});
    const int steps = std::clamp(static_cast<int>(std::ceil(maxd / 0.2f)), 1, 1024);
    const glm::vec3 d = delta / static_cast<float>(steps);

    for (int s = 0; s < steps; ++s) {
        if (d.x != 0.0f) {
            c.x += d.x;
            for (const AABB& b : boxes) {
                if (!overlap(c, h, b)) continue;
                c.x = d.x > 0.0f ? b.min.x - h.x - kEps : b.max.x + h.x + kEps;
                r.hitX = true;
                r.wallNormal.x += d.x > 0.0f ? -1.0f : 1.0f;
            }
        }
        if (d.z != 0.0f) {
            c.z += d.z;
            for (const AABB& b : boxes) {
                if (!overlap(c, h, b)) continue;
                c.z = d.z > 0.0f ? b.min.z - h.z - kEps : b.max.z + h.z + kEps;
                r.hitZ = true;
                r.wallNormal.z += d.z > 0.0f ? -1.0f : 1.0f;
            }
        }
        if (d.y != 0.0f) {
            c.y += d.y;
            for (const AABB& b : boxes) {
                if (!overlap(c, h, b)) continue;
                if (d.y < 0.0f) {
                    c.y = b.max.y + h.y + kEps;
                    r.landed = true;
                } else {
                    c.y = b.min.y - h.y - kEps;
                    r.hitCeiling = true;
                }
                r.hitY = true;
            }
        }
    }

    const float len = glm::length(r.wallNormal);
    r.wallNormal = len > 1e-6f ? r.wallNormal / len : glm::vec3(0.0f);
    return r;
}
