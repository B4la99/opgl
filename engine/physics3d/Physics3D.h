#pragma once
// 3D-Physik mit Jolt hinter einer kleinen Schnittstelle (Jolt selbst ist hier nicht sichtbar).
//
//   PhysicsWorld world;
//   world.addBox(PhysicsWorld::Type::Static, {0, -0.5f, 0}, {50, 1, 50});          // Boden
//   auto ball = world.addSphere(PhysicsWorld::Type::Dynamic, {0, 5, 0}, 1.0f);      // faellt
//   world.update(frameDt);                                                           // feste 60-Hz-Schritte
//   glm::mat4 m = world.transform(ball);                                             // zum Zeichnen
//
// Koordinaten: Meter, y nach oben. Groessen sind volle Ausdehnungen (Box: Breite/Hoehe/Tiefe, Kugel: Durchmesser).

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <memory>
#include <vector>

struct PhysicsOptions {
    float friction = 0.5f;
    float restitution = 0.0f;   // 0 = kein Abprallen, 1 = voll
    float mass = 0.0f;          // 0 = aus Groesse und Dichte
    bool sensor = false;        // Ausloeser: meldet Beruehrung, kollidiert nicht
    uint64_t userData = 0;      // frei fuer dich (z.B. Entity-Nummer)
};

class PhysicsWorld {
public:
    using Body = uint32_t;
    static constexpr Body kNone = 0xFFFFFFFFu;

    enum class Type { Static, Dynamic, Kinematic };

    using Options = PhysicsOptions;

    struct RayHit {
        Body body = kNone;
        glm::vec3 point{0.0f};
        glm::vec3 normal{0.0f, 1.0f, 0.0f};
        float distance = 0.0f;
    };

    struct Contact {
        Body a = kNone, b = kNone;
        glm::vec3 point{0.0f};
        glm::vec3 normal{0.0f};
        float speed = 0.0f;       // Relativgeschwindigkeit beim Aufprall (fuer Sounds/Partikel)
        bool sensor = false;
    };

    explicit PhysicsWorld(const glm::vec3& gravity = glm::vec3(0.0f, -9.81f, 0.0f));
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // ---- Koerper anlegen / entfernen ----
    Body addBox(Type type, const glm::vec3& position, const glm::vec3& size, const glm::quat& rotation = glm::quat(1, 0, 0, 0), const Options& options = {});
    Body addSphere(Type type, const glm::vec3& position, float diameter, const Options& options = {});
    Body addCapsule(Type type, const glm::vec3& position, float diameter, float height, const Options& options = {});  // height = gesamt
    // Statisches Dreiecksnetz (Gelaende, Level-Geometrie); Indizes in Dreiergruppen.
    Body addMesh(const std::vector<glm::vec3>& vertices, const std::vector<uint32_t>& indices, const glm::vec3& position = glm::vec3(0.0f),
                 const Options& options = {});
    void remove(Body body);
    bool valid(Body body) const;
    int bodyCount() const;

    // ---- Zustand ----
    glm::vec3 position(Body body) const;
    glm::quat rotation(Body body) const;
    glm::mat4 transform(Body body) const;
    glm::vec3 velocity(Body body) const;
    glm::vec3 angularVelocity(Body body) const;
    uint64_t userData(Body body) const;
    void setPosition(Body body, const glm::vec3& position);
    void setRotation(Body body, const glm::quat& rotation);
    void setVelocity(Body body, const glm::vec3& velocity);
    void addImpulse(Body body, const glm::vec3& impulse);
    void addForce(Body body, const glm::vec3& force);   // einmalig pro update-Schritt
    void moveKinematic(Body body, const glm::vec3& target, const glm::quat& rotation, float dt);  // fuer bewegte Plattformen
    bool awake(Body body) const;

    // ---- Simulation ----
    // Rechnet mit festen 1/60-Schritten (bis zu 5 pro Aufruf); gibt die Anzahl der Schritte zurueck.
    int update(float frameDt);
    void setGravity(const glm::vec3& g);

    // ---- Abfragen ----
    bool raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, RayHit& hit) const;
    // Beruehrungen seit dem letzten Aufruf (und leert die Liste).
    std::vector<Contact> takeContacts();

private:
    friend class PhysicsCharacter;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Spielerfigur mit Kapsel: laeuft Rampen und Treppen, bleibt am Boden haften, springt. Folgt keiner
// Rigid-Body-Physik, sondern dem Ablauf "Wunschgeschwindigkeit -> sicher bewegen".
class PhysicsCharacter {
public:
    PhysicsCharacter(PhysicsWorld& world, const glm::vec3& feetPosition, float height = 1.8f, float diameter = 0.7f);
    ~PhysicsCharacter();
    PhysicsCharacter(const PhysicsCharacter&) = delete;
    PhysicsCharacter& operator=(const PhysicsCharacter&) = delete;

    void setVelocity(const glm::vec3& horizontal);  // Wunsch-Geschwindigkeit in der Ebene (y wird ignoriert)
    void jump(float speed);                          // nur am Boden wirksam
    void update(float dt);                           // pro Frame, danach position() lesen

    glm::vec3 position() const;   // Fuesse
    void setPosition(const glm::vec3& feet);
    bool onGround() const;
    glm::vec3 velocity() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
