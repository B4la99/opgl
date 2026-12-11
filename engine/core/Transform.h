#pragma once

#include <glm/glm.hpp>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

// Position, Drehung (Euler, Radiant: x = Pitch, y = Yaw, z = Roll) und Skalierung.
struct Transform {
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f};
    glm::vec3 scale{1.0f};

    // Reihenfolge: erst skalieren, dann drehen, dann verschieben
    glm::mat4 matrix() const {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
        m = glm::rotate(m, rotation.y, glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::rotate(m, rotation.x, glm::vec3(1.0f, 0.0f, 0.0f));
        m = glm::rotate(m, rotation.z, glm::vec3(0.0f, 0.0f, 1.0f));
        return glm::scale(m, scale);
    }
    operator glm::mat4() const { return matrix(); }  // ueberall, wo eine Matrix erwartet wird, reicht eine Transform

    // Kurzschreibweise zum Verketten:  Transform::at({0, 1, 0}).yaw(time).size(2)
    static Transform at(const glm::vec3& p) {
        Transform t;
        t.position = p;
        return t;
    }
    Transform moved(const glm::vec3& d) const { Transform t = *this; t.position += d; return t; }
    Transform yaw(float radians) const { Transform t = *this; t.rotation.y = radians; return t; }      // um die Hochachse
    Transform pitch(float radians) const { Transform t = *this; t.rotation.x = radians; return t; }
    Transform roll(float radians) const { Transform t = *this; t.rotation.z = radians; return t; }
    Transform size(float s) const { Transform t = *this; t.scale = glm::vec3(s); return t; }
    Transform size(const glm::vec3& s) const { Transform t = *this; t.scale = s; return t; }
    Transform size(float x, float y, float z) const { return size(glm::vec3(x, y, z)); }

    // Blickrichtung setzen (Weltraum, Roll bleibt 0): forward() zeigt danach in diese Richtung
    Transform facing(const glm::vec3& direction) const {
        Transform t = *this;
        const glm::vec3 d = glm::normalize(direction);
        t.rotation.x = std::asin(std::fmax(-1.0f, std::fmin(1.0f, d.y)));
        t.rotation.y = std::atan2(-d.x, -d.z);
        t.rotation.z = 0.0f;
        return t;
    }
    Transform lookAt(const glm::vec3& target) const { return facing(target - position); }

    // Vorwaerts/oben/rechts im Weltraum (nach der Drehung), z.B. fuer Bewegung "in Blickrichtung"
    glm::vec3 forward() const { return glm::vec3(matrix() * glm::vec4(0, 0, -1, 0)); }
    glm::vec3 up() const { return glm::vec3(matrix() * glm::vec4(0, 1, 0, 0)); }
    glm::vec3 right() const { return glm::vec3(matrix() * glm::vec4(1, 0, 0, 0)); }
};

// Kind-Transform in einem Eltern-Transform:  parent * child  (Ergebnis ist eine Matrix)
inline glm::mat4 operator*(const Transform& parent, const Transform& child) { return parent.matrix() * child.matrix(); }
inline glm::mat4 operator*(const glm::mat4& parent, const Transform& child) { return parent * child.matrix(); }

// Kuerzester Weg zwischen zwei Winkeln (Radiant), t = 0..1
float lerpAngle(float a, float b, float t);
