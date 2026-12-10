#pragma once

#include <glm/glm.hpp>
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
};

// Kuerzester Weg zwischen zwei Winkeln (Radiant), t = 0..1
float lerpAngle(float a, float b, float t);
