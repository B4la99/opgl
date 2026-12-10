#pragma once
// Beschreibung von Licht und Umgebung. Reine Daten, ohne Verhalten: der Renderer liest sie jedes Frame.

#include <glm/glm.hpp>

#include <string>

struct Light {
    enum class Type { Directional, Point, Spot };
    Type type = Type::Directional;
    glm::vec3 color{1.0f};
    float intensity = 3.0f;            // Directional ~3, Point/Spot je nach Reichweite
    glm::vec3 position{0.0f};          // Point, Spot
    glm::vec3 direction{0.3f, -1.0f, -0.2f};  // Directional: Richtung des Lichts (von der Lampe weg), Spot
    float range = 20.0f;               // Point, Spot: ab hier 0
    float innerAngle = 20.0f;          // Spot, Grad
    float outerAngle = 30.0f;          // Spot, Grad
    bool castShadow = false;           // nur das erste Directional-Licht mit true wirft Schatten

    static Light sun(const glm::vec3& direction, const glm::vec3& color = glm::vec3(1.0f, 0.96f, 0.88f), float intensity = 3.0f, bool shadow = true) {
        Light l;
        l.type = Type::Directional;
        l.direction = direction;
        l.color = color;
        l.intensity = intensity;
        l.castShadow = shadow;
        return l;
    }
    static Light point(const glm::vec3& position, const glm::vec3& color = glm::vec3(1.0f), float intensity = 20.0f, float range = 15.0f) {
        Light l;
        l.type = Type::Point;
        l.position = position;
        l.color = color;
        l.intensity = intensity;
        l.range = range;
        return l;
    }
    static Light spot(const glm::vec3& position, const glm::vec3& direction, const glm::vec3& color = glm::vec3(1.0f), float intensity = 40.0f,
                      float range = 25.0f, float inner = 15.0f, float outer = 25.0f) {
        Light l;
        l.type = Type::Spot;
        l.position = position;
        l.direction = direction;
        l.color = color;
        l.intensity = intensity;
        l.range = range;
        l.innerAngle = inner;
        l.outerAngle = outer;
        return l;
    }
};

struct Environment {
    enum class Sky { Gradient, Color, Cube };
    Sky sky = Sky::Gradient;
    glm::vec3 skyTop{0.18f, 0.38f, 0.80f};      // Gradient (sRGB)
    glm::vec3 skyHorizon{0.70f, 0.80f, 0.92f};
    glm::vec3 skyGround{0.30f, 0.27f, 0.24f};
    glm::vec3 skyColor{0.45f, 0.6f, 0.8f};      // Color: einfarbig (sRGB); beginFrame(.., clear) setzt das ebenfalls
    std::string cubemap;                         // Cube: textures/<name>_px.png ... _nz.png
    float ambient = 1.0f;                        // Staerke des Umgebungslichts aus dem Himmel
    float exposure = 1.0f;
    bool tonemap = true;                         // ACES; aus = nur Gamma
    float fogDensity = 0.0f;                     // 0 = aus; exponentiell
    bool fogFromSky = true;                      // Nebel hat die Farbe des Horizonts
    glm::vec3 fogColor{0.7f, 0.8f, 0.92f};       // sonst diese (sRGB)
};
