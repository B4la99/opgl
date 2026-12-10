#include "physics3d/Physics3D.h"

#include "core/Log.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <thread>

JPH_SUPPRESS_WARNINGS

namespace {

namespace Layers {
constexpr JPH::ObjectLayer NonMoving = 0;
constexpr JPH::ObjectLayer Moving = 1;
constexpr JPH::ObjectLayer Count = 2;
}  // namespace Layers

namespace BPLayers {
constexpr JPH::BroadPhaseLayer NonMoving(0);
constexpr JPH::BroadPhaseLayer Moving(1);
constexpr JPH::uint Count = 2;
}  // namespace BPLayers

class ObjectLayerPairFilterImpl final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        return a == Layers::Moving || b == Layers::Moving;  // Statisches kollidiert nur mit Beweglichem
    }
};

class BPLayerInterfaceImpl final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return BPLayers::Count; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return layer == Layers::NonMoving ? BPLayers::NonMoving : BPLayers::Moving;
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return static_cast<JPH::BroadPhaseLayer::Type>(layer) == 0 ? "NON_MOVING" : "MOVING";
    }
#endif
};

class ObjectVsBPLayerFilterImpl final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer bp) const override {
        return layer == Layers::Moving || bp == BPLayers::Moving;
    }
};

void traceImpl(const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, args);
    va_end(args);
    LOG_WARN("Jolt: %s", buf);
}

// Jolt braucht globale Einrichtung genau einmal, solange mindestens eine Welt lebt.
std::mutex g_initMutex;
int g_worlds = 0;

void joltInit() {
    std::lock_guard<std::mutex> lock(g_initMutex);
    if (g_worlds++ > 0) return;
    JPH::RegisterDefaultAllocator();
    JPH::Trace = traceImpl;
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();
}

void joltShutdown() {
    std::lock_guard<std::mutex> lock(g_initMutex);
    if (--g_worlds > 0) return;
    JPH::UnregisterTypes();
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
}

JPH::Vec3 toJ(const glm::vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
glm::vec3 toG(JPH::Vec3Arg v) { return glm::vec3(v.GetX(), v.GetY(), v.GetZ()); }
JPH::Quat toJ(const glm::quat& q) { return JPH::Quat(q.x, q.y, q.z, q.w); }
glm::quat toG(JPH::QuatArg q) { return glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ()); }

}  // namespace

// ---- PhysicsWorld ------------------------------------------------------------------------------------------

struct PhysicsWorld::Impl {
    BPLayerInterfaceImpl bpInterface;
    ObjectVsBPLayerFilterImpl objectVsBp;
    ObjectLayerPairFilterImpl objectPair;
    JPH::TempAllocatorImpl temp{8 * 1024 * 1024};
    JPH::JobSystemThreadPool jobs{JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, static_cast<int>(std::max(1u, std::thread::hardware_concurrency()) - 1)};
    JPH::PhysicsSystem system;
    float accumulator = 0.0f;
    int count = 0;

    struct Listener final : public JPH::ContactListener {
        std::mutex mutex;
        std::vector<Contact> contacts;
        void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override {
            Contact c;
            c.a = a.GetID().GetIndexAndSequenceNumber();
            c.b = b.GetID().GetIndexAndSequenceNumber();
            c.point = toG(JPH::Vec3(m.GetWorldSpaceContactPointOn1(0)));
            c.normal = toG(m.mWorldSpaceNormal);
            c.speed = (a.GetLinearVelocity() - b.GetLinearVelocity()).Length();
            c.sensor = a.IsSensor() || b.IsSensor();
            std::lock_guard<std::mutex> lock(mutex);
            if (contacts.size() < 1024) contacts.push_back(c);
        }
    } listener;
};

PhysicsWorld::PhysicsWorld(const glm::vec3& gravity) {
    joltInit();
    impl_ = std::make_unique<Impl>();
    impl_->system.Init(8192, 0, 8192, 8192, impl_->bpInterface, impl_->objectVsBp, impl_->objectPair);
    impl_->system.SetGravity(toJ(gravity));
    impl_->system.SetContactListener(&impl_->listener);
}

PhysicsWorld::~PhysicsWorld() {
    impl_.reset();
    joltShutdown();
}

namespace {
JPH::BodyID idOf(PhysicsWorld::Body b) { return JPH::BodyID(b); }
}  // namespace

static PhysicsWorld::Body createBody(JPH::PhysicsSystem& sys, int& count, JPH::ShapeRefC shape, PhysicsWorld::Type type, const glm::vec3& pos,
                                     const glm::quat& rot, const PhysicsWorld::Options& o) {
    const JPH::EMotionType mt = type == PhysicsWorld::Type::Static ? JPH::EMotionType::Static
                              : type == PhysicsWorld::Type::Kinematic ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic;
    JPH::BodyCreationSettings s(shape, JPH::RVec3(pos.x, pos.y, pos.z), toJ(rot), mt, type == PhysicsWorld::Type::Static ? Layers::NonMoving : Layers::Moving);
    s.mFriction = o.friction;
    s.mRestitution = o.restitution;
    s.mIsSensor = o.sensor;
    s.mUserData = o.userData;
    if (o.mass > 0.0f && type == PhysicsWorld::Type::Dynamic) {
        s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        s.mMassPropertiesOverride.mMass = o.mass;
    }
    JPH::BodyInterface& bi = sys.GetBodyInterface();
    const JPH::BodyID id = bi.CreateAndAddBody(s, type == PhysicsWorld::Type::Static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    if (id.IsInvalid()) {
        LOG_ERROR("Physik: zu viele Koerper");
        return PhysicsWorld::kNone;
    }
    ++count;
    return id.GetIndexAndSequenceNumber();
}

PhysicsWorld::Body PhysicsWorld::addBox(Type type, const glm::vec3& position, const glm::vec3& size, const glm::quat& rotation, const Options& o) {
    const glm::vec3 h = glm::max(size * 0.5f, glm::vec3(0.01f));
    return createBody(impl_->system, impl_->count, new JPH::BoxShape(toJ(h), std::min(0.05f, std::min(h.x, std::min(h.y, h.z)))), type, position, rotation, o);
}

PhysicsWorld::Body PhysicsWorld::addSphere(Type type, const glm::vec3& position, float diameter, const Options& o) {
    return createBody(impl_->system, impl_->count, new JPH::SphereShape(std::max(diameter * 0.5f, 0.01f)), type, position, glm::quat(1, 0, 0, 0), o);
}

PhysicsWorld::Body PhysicsWorld::addCapsule(Type type, const glm::vec3& position, float diameter, float height, const Options& o) {
    const float r = std::max(diameter * 0.5f, 0.01f);
    const float half = std::max(height * 0.5f - r, 0.01f);
    return createBody(impl_->system, impl_->count, new JPH::CapsuleShape(half, r), type, position, glm::quat(1, 0, 0, 0), o);
}

PhysicsWorld::Body PhysicsWorld::addMesh(const std::vector<glm::vec3>& vertices, const std::vector<uint32_t>& indices, const glm::vec3& position, const Options& o) {
    JPH::TriangleList tris;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const glm::vec3 &a = vertices[indices[i]], &b = vertices[indices[i + 1]], &c = vertices[indices[i + 2]];
        tris.push_back(JPH::Triangle(JPH::Float3(a.x, a.y, a.z), JPH::Float3(b.x, b.y, b.z), JPH::Float3(c.x, c.y, c.z)));
    }
    if (tris.empty()) return kNone;
    JPH::MeshShapeSettings settings(tris);
    const JPH::ShapeSettings::ShapeResult res = settings.Create();
    if (res.HasError()) {
        LOG_ERROR("Physik-Netz: %s", res.GetError().c_str());
        return kNone;
    }
    return createBody(impl_->system, impl_->count, res.Get(), Type::Static, position, glm::quat(1, 0, 0, 0), o);
}

void PhysicsWorld::remove(Body body) {
    if (!valid(body)) return;
    JPH::BodyInterface& bi = impl_->system.GetBodyInterface();
    bi.RemoveBody(idOf(body));
    bi.DestroyBody(idOf(body));
    --impl_->count;
}

bool PhysicsWorld::valid(Body body) const {
    return body != kNone && impl_->system.GetBodyInterface().IsAdded(idOf(body));
}

int PhysicsWorld::bodyCount() const {
    return impl_->count;
}

glm::vec3 PhysicsWorld::position(Body b) const {
    const JPH::RVec3 p = impl_->system.GetBodyInterface().GetPosition(idOf(b));
    return glm::vec3(p.GetX(), p.GetY(), p.GetZ());
}
glm::quat PhysicsWorld::rotation(Body b) const {
    return toG(impl_->system.GetBodyInterface().GetRotation(idOf(b)));
}
glm::mat4 PhysicsWorld::transform(Body b) const {
    glm::mat4 m = glm::mat4_cast(rotation(b));
    m[3] = glm::vec4(position(b), 1.0f);
    return m;
}
glm::vec3 PhysicsWorld::velocity(Body b) const {
    return toG(impl_->system.GetBodyInterface().GetLinearVelocity(idOf(b)));
}
glm::vec3 PhysicsWorld::angularVelocity(Body b) const {
    return toG(impl_->system.GetBodyInterface().GetAngularVelocity(idOf(b)));
}
uint64_t PhysicsWorld::userData(Body b) const {
    return impl_->system.GetBodyInterface().GetUserData(idOf(b));
}
void PhysicsWorld::setPosition(Body b, const glm::vec3& p) {
    impl_->system.GetBodyInterface().SetPosition(idOf(b), JPH::RVec3(p.x, p.y, p.z), JPH::EActivation::Activate);
}
void PhysicsWorld::setRotation(Body b, const glm::quat& q) {
    impl_->system.GetBodyInterface().SetRotation(idOf(b), toJ(q), JPH::EActivation::Activate);
}
void PhysicsWorld::setVelocity(Body b, const glm::vec3& v) {
    impl_->system.GetBodyInterface().SetLinearVelocity(idOf(b), toJ(v));
}
void PhysicsWorld::addImpulse(Body b, const glm::vec3& i) {
    impl_->system.GetBodyInterface().AddImpulse(idOf(b), toJ(i));
}
void PhysicsWorld::addForce(Body b, const glm::vec3& f) {
    impl_->system.GetBodyInterface().AddForce(idOf(b), toJ(f));
}
void PhysicsWorld::moveKinematic(Body b, const glm::vec3& target, const glm::quat& rot, float dt) {
    impl_->system.GetBodyInterface().MoveKinematic(idOf(b), JPH::RVec3(target.x, target.y, target.z), toJ(rot), dt);
}
bool PhysicsWorld::awake(Body b) const {
    return impl_->system.GetBodyInterface().IsActive(idOf(b));
}

int PhysicsWorld::update(float frameDt) {
    constexpr float step = 1.0f / 60.0f;
    impl_->accumulator += std::min(frameDt, 0.25f);
    int steps = 0;
    while (impl_->accumulator >= step && steps < 5) {
        impl_->system.Update(step, 1, &impl_->temp, &impl_->jobs);
        impl_->accumulator -= step;
        ++steps;
    }
    if (steps == 5) impl_->accumulator = 0.0f;  // zu weit zurueck: aufholen aufgeben
    return steps;
}

void PhysicsWorld::setGravity(const glm::vec3& g) {
    impl_->system.SetGravity(toJ(g));
}

bool PhysicsWorld::raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, RayHit& hit) const {
    const float len = glm::length(direction);
    if (len < 1e-6f || maxDistance <= 0.0f) return false;
    const glm::vec3 d = direction / len * maxDistance;
    JPH::RRayCast ray(JPH::RVec3(origin.x, origin.y, origin.z), toJ(d));
    JPH::RayCastResult result;
    if (!impl_->system.GetNarrowPhaseQuery().CastRay(ray, result)) return false;
    hit.body = result.mBodyID.GetIndexAndSequenceNumber();
    const JPH::RVec3 p = ray.GetPointOnRay(result.mFraction);
    hit.point = glm::vec3(p.GetX(), p.GetY(), p.GetZ());
    hit.distance = result.mFraction * maxDistance;
    JPH::BodyLockRead lock(impl_->system.GetBodyLockInterface(), result.mBodyID);
    hit.normal = lock.Succeeded() ? toG(lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, p)) : glm::vec3(0, 1, 0);
    return true;
}

std::vector<PhysicsWorld::Contact> PhysicsWorld::takeContacts() {
    std::lock_guard<std::mutex> lock(impl_->listener.mutex);
    std::vector<Contact> out;
    out.swap(impl_->listener.contacts);
    return out;
}

// ---- PhysicsCharacter --------------------------------------------------------------------------------------

struct PhysicsCharacter::Impl {
    PhysicsWorld::Impl* world = nullptr;
    JPH::Ref<JPH::CharacterVirtual> character;
    float halfHeight = 0.9f;
    glm::vec3 horizontal{0.0f};
    float vy = 0.0f;
    float jumpSpeed = 0.0f;
};

PhysicsCharacter::PhysicsCharacter(PhysicsWorld& world, const glm::vec3& feet, float height, float diameter) : impl_(std::make_unique<Impl>()) {
    impl_->world = world.impl_.get();
    const float r = std::max(diameter * 0.5f, 0.05f);
    const float half = std::max(height * 0.5f - r, 0.01f);
    impl_->halfHeight = half + r;

    JPH::CharacterVirtualSettings s;
    s.mShape = new JPH::CapsuleShape(half, r);
    s.mUp = JPH::Vec3::sAxisY();
    s.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -r);  // nur der untere Teil zaehlt als Standflaeche
    s.mMaxSlopeAngle = JPH::DegreesToRadians(50.0f);
    impl_->character = new JPH::CharacterVirtual(&s, JPH::RVec3(feet.x, feet.y + impl_->halfHeight, feet.z), JPH::Quat::sIdentity(), 0, &impl_->world->system);
}

PhysicsCharacter::~PhysicsCharacter() = default;

void PhysicsCharacter::setVelocity(const glm::vec3& h) {
    impl_->horizontal = glm::vec3(h.x, 0.0f, h.z);
}

void PhysicsCharacter::jump(float speed) {
    impl_->jumpSpeed = speed;
}

void PhysicsCharacter::update(float dt) {
    Impl& I = *impl_;
    JPH::PhysicsSystem& sys = I.world->system;
    const JPH::Vec3 gravity = sys.GetGravity();
    const bool grounded = I.character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    if (grounded && I.vy <= 0.0f) I.vy = 0.0f;
    else I.vy += gravity.GetY() * dt;
    if (I.jumpSpeed > 0.0f && grounded) I.vy = I.jumpSpeed;
    I.jumpSpeed = 0.0f;

    I.character->SetLinearVelocity(JPH::Vec3(I.horizontal.x, I.vy, I.horizontal.z));
    JPH::CharacterVirtual::ExtendedUpdateSettings settings;
    I.character->ExtendedUpdate(dt, gravity, settings, sys.GetDefaultBroadPhaseLayerFilter(Layers::Moving), sys.GetDefaultLayerFilter(Layers::Moving),
                                {}, {}, I.world->temp);
    I.vy = I.character->GetLinearVelocity().GetY();
}

glm::vec3 PhysicsCharacter::position() const {
    const JPH::RVec3 p = impl_->character->GetPosition();
    return glm::vec3(p.GetX(), p.GetY() - impl_->halfHeight, p.GetZ());
}

void PhysicsCharacter::setPosition(const glm::vec3& feet) {
    impl_->character->SetPosition(JPH::RVec3(feet.x, feet.y + impl_->halfHeight, feet.z));
    impl_->vy = 0.0f;
}

bool PhysicsCharacter::onGround() const {
    return impl_->character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
}

glm::vec3 PhysicsCharacter::velocity() const {
    return toG(impl_->character->GetLinearVelocity());
}
