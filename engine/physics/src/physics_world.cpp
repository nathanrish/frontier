#include "frontier/physics/physics_world.h"

#include <Jolt/Jolt.h>
// Jolt.h must come first.
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <mutex>
#include <string>
#include <utility>

namespace frontier {

struct StaticGeometry::Data {
    JPH::RefConst<JPH::Shape> shape;
};

namespace {

constexpr JPH::ObjectLayer kStaticLayer = 0;
constexpr JPH::ObjectLayer kMovingLayer = 1;
constexpr JPH::uint kMaxBodies = 4096;
constexpr JPH::uint kMaxPairs = 8192;
constexpr JPH::uint kMaxContacts = 4096;
constexpr JPH::uint kTempBytes = 8U * 1024U * 1024U;
constexpr float kGravity = -18.0F; // Heavier than real, so jumps feel right.

JPH::Vec3 ToJolt(const Vec3& v) {
    return {v.x, v.y, v.z};
}
JPH::Quat ToJolt(const Quat& q) {
    return {q.x, q.y, q.z, q.w};
}
Vec3 FromJolt(JPH::Vec3Arg v) {
    return {v.GetX(), v.GetY(), v.GetZ()};
}
Quat FromJolt(JPH::QuatArg q) {
    return {q.GetW(), q.GetX(), q.GetY(), q.GetZ()};
}

Error MakeError(ErrorCode code, std::string message) {
    return {.code = code,
            .subsystem = "physics",
            .message = std::move(message),
            .recoverability = Recoverability::Recoverable,
            .resource = {},
            .context = {}};
}

/// Jolt keeps global type tables. The first world creates them and the last one removes them.
class JoltRuntime {
public:
    JoltRuntime() {
        const std::scoped_lock lock(mutex);
        if (users++ == 0) {
            JPH::RegisterDefaultAllocator();
            JPH::Factory::sInstance = new JPH::Factory();
            JPH::RegisterTypes();
        }
    }
    ~JoltRuntime() {
        const std::scoped_lock lock(mutex);
        if (--users == 0) {
            JPH::UnregisterTypes();
            delete JPH::Factory::sInstance;
            JPH::Factory::sInstance = nullptr;
        }
    }
    JoltRuntime(const JoltRuntime&) = delete;
    JoltRuntime& operator=(const JoltRuntime&) = delete;

private:
    static inline std::mutex mutex;
    static inline int users = 0;
};

class LayerInterface final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return JPH::BroadPhaseLayer(static_cast<JPH::BroadPhaseLayer::Type>(layer));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer == JPH::BroadPhaseLayer(0) ? "static" : "moving";
    }
#endif
};

/// Static things never need testing against each other.
class ObjectVsLayer final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer object, JPH::BroadPhaseLayer layer) const override {
        return object == kMovingLayer || layer == JPH::BroadPhaseLayer(1);
    }
};
class ObjectVsObject final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        return a == kMovingLayer || b == kMovingLayer;
    }
};

JPH::Ref<JPH::ShapeSettings> MakeSettings(const ShapeDesc& desc) {
    // The rounding radius may not exceed the smallest half-extent.
    if (const auto* box = std::get_if<BoxShape>(&desc)) {
        const float smallest = std::min({box->halfSize.x, box->halfSize.y, box->halfSize.z});
        return new JPH::BoxShapeSettings(ToJolt(box->halfSize), std::min(0.05F, smallest * 0.5F));
    }
    if (const auto* cylinder = std::get_if<CylinderShape>(&desc)) {
        const float smallest = std::min(cylinder->radius, cylinder->halfHeight);
        return new JPH::CylinderShapeSettings(cylinder->halfHeight, cylinder->radius,
                                              std::min(0.05F, smallest * 0.5F));
    }
    return new JPH::SphereShapeSettings(std::get<SphereShape>(desc).radius);
}

Result<JPH::RefConst<JPH::Shape>> Finish(const JPH::ShapeSettings& settings) {
    const JPH::ShapeSettings::ShapeResult result = settings.Create();
    if (result.HasError()) {
        return std::unexpected(
            MakeError(ErrorCode::InvalidArgument, std::string(result.GetError().c_str())));
    }
    return JPH::RefConst<JPH::Shape>(result.Get().GetPtr());
}

} // namespace

struct PhysicsWorld::Impl {
    struct Character {
        JPH::Ref<JPH::CharacterVirtual> body;
        float stepHeight{0.4F};
    };

    Impl() : temp(kTempBytes), jobs(JPH::cMaxPhysicsJobs) {
        system.Init(kMaxBodies, 0, kMaxPairs, kMaxContacts, layers, objectVsLayer, objectVsObject);
        system.SetGravity({0.0F, kGravity, 0.0F});
    }

    [[nodiscard]] Result<BodyHandle> Add(const JPH::BodyCreationSettings& settings,
                                         JPH::EActivation activation) {
        const JPH::BodyID id = system.GetBodyInterface().CreateAndAddBody(settings, activation);
        if (id.IsInvalid()) {
            return std::unexpected(MakeError(ErrorCode::OutOfMemory, "too many physics bodies"));
        }
        const BodyHandle handle = bodies.Insert(id);
        system.GetBodyInterface().SetUserData(
            id, (static_cast<JPH::uint64>(handle.generation) << 32U) | handle.index);
        return handle;
    }

    // Declaration order matters: the runtime must outlive everything that uses Jolt.
    JoltRuntime runtime;
    JPH::TempAllocatorImpl temp;
    JPH::JobSystemSingleThreaded jobs;
    LayerInterface layers;
    ObjectVsLayer objectVsLayer;
    ObjectVsObject objectVsObject;
    JPH::PhysicsSystem system;
    HandlePool<JPH::BodyID, BodyTag> bodies;
    HandlePool<Character, CharacterTag> characters;
};

PhysicsWorld::PhysicsWorld(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
PhysicsWorld::~PhysicsWorld() = default;

Result<std::unique_ptr<PhysicsWorld>> PhysicsWorld::Create() {
    return std::unique_ptr<PhysicsWorld>(new PhysicsWorld(std::make_unique<Impl>()));
}

Result<StaticGeometry> PhysicsWorld::BuildGeometry(const std::optional<HeightFieldDesc>& ground,
                                                   std::span<const PlacedShape> shapes) {
    if (!ground && shapes.empty()) {
        return std::unexpected(MakeError(ErrorCode::InvalidArgument, "geometry is empty"));
    }
    JPH::StaticCompoundShapeSettings compound;
    if (ground) {
        const std::size_t expected = std::size_t{ground->side} * ground->side;
        if (ground->side < 4 || ground->heights.size() != expected) {
            return std::unexpected(
                MakeError(ErrorCode::InvalidArgument, "height field needs side * side samples"));
        }
        const JPH::Ref<JPH::HeightFieldShapeSettings> field = new JPH::HeightFieldShapeSettings(
            ground->heights.data(), ToJolt(ground->origin),
            {ground->spacing, 1.0F, ground->spacing}, ground->side);
        const auto shape = Finish(*field);
        if (!shape) {
            return std::unexpected(shape.error());
        }
        compound.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), shape->GetPtr());
    }
    for (const PlacedShape& placed : shapes) {
        compound.AddShape(ToJolt(placed.position), ToJolt(placed.rotation),
                          MakeSettings(placed.shape));
    }
    const auto shape = Finish(compound);
    if (!shape) {
        return std::unexpected(shape.error());
    }
    return StaticGeometry(
        std::make_shared<const StaticGeometry::Data>(StaticGeometry::Data{*shape}));
}

Result<BodyHandle> PhysicsWorld::AddStatic(const StaticGeometry& geometry) {
    if (!geometry) {
        return std::unexpected(MakeError(ErrorCode::InvalidArgument, "geometry is empty"));
    }
    JPH::BodyCreationSettings settings(geometry.Get()->shape, JPH::RVec3::sZero(),
                                       JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                       kStaticLayer);
    settings.mFriction = 0.7F;
    return impl_->Add(settings, JPH::EActivation::DontActivate);
}

Result<BodyHandle> PhysicsWorld::AddDynamic(const DynamicBodyDesc& desc) {
    const auto shape = Finish(*MakeSettings(desc.shape));
    if (!shape) {
        return std::unexpected(shape.error());
    }
    JPH::BodyCreationSettings settings(*shape, ToJolt(desc.position), ToJolt(desc.rotation),
                                       JPH::EMotionType::Dynamic, kMovingLayer);
    settings.mFriction = desc.friction;
    settings.mAngularDamping = 0.3F;
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    settings.mMassPropertiesOverride.mMass = desc.mass;
    return impl_->Add(settings, JPH::EActivation::Activate);
}

void PhysicsWorld::Remove(BodyHandle handle) {
    if (const JPH::BodyID* id = impl_->bodies.Get(handle)) {
        JPH::BodyInterface& bodies = impl_->system.GetBodyInterface();
        bodies.RemoveBody(*id);
        bodies.DestroyBody(*id);
        impl_->bodies.Remove(handle);
    }
}

std::optional<BodyTransform> PhysicsWorld::Transform(BodyHandle handle) const {
    const JPH::BodyID* id = impl_->bodies.Get(handle);
    if (id == nullptr) {
        return std::nullopt;
    }
    JPH::RVec3 position;
    JPH::Quat rotation = JPH::Quat::sIdentity();
    impl_->system.GetBodyInterface().GetPositionAndRotation(*id, position, rotation);
    return BodyTransform{FromJolt(position), FromJolt(rotation)};
}

void PhysicsWorld::SetTransform(BodyHandle handle, const BodyTransform& transform) {
    if (const JPH::BodyID* id = impl_->bodies.Get(handle)) {
        impl_->system.GetBodyInterface().SetPositionRotationAndVelocity(
            *id, ToJolt(transform.position), ToJolt(glm::normalize(transform.rotation)),
            JPH::Vec3::sZero(), JPH::Vec3::sZero());
    }
}

void PhysicsWorld::AddImpulse(BodyHandle handle, const Vec3& impulse) {
    if (const JPH::BodyID* id = impl_->bodies.Get(handle)) {
        impl_->system.GetBodyInterface().AddImpulse(*id, ToJolt(impulse));
    }
}

Result<CharacterHandle> PhysicsWorld::AddCharacter(const CharacterDesc& desc,
                                                   const Vec3& position) {
    if (desc.radius <= 0.0F || desc.height <= desc.radius * 2.0F) {
        return std::unexpected(
            MakeError(ErrorCode::InvalidArgument, "character must be taller than it is wide"));
    }
    // The capsule is lifted so that its bottom sits at the character position.
    const JPH::RotatedTranslatedShapeSettings shapeSettings(
        JPH::Vec3(0.0F, desc.height * 0.5F, 0.0F), JPH::Quat::sIdentity(),
        new JPH::CapsuleShape((desc.height * 0.5F) - desc.radius, desc.radius));
    const auto shape = Finish(shapeSettings);
    if (!shape) {
        return std::unexpected(shape.error());
    }
    JPH::CharacterVirtualSettings settings;
    settings.mShape = *shape;
    settings.mMass = desc.mass;
    settings.mMaxSlopeAngle = desc.maxSlope;
    settings.mMaxStrength = 400.0F;
    // Ignore contacts above the bottom sphere when deciding what the character stands on.
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -desc.radius);
    return impl_->characters.Insert(
        {new JPH::CharacterVirtual(&settings, ToJolt(position), JPH::Quat::sIdentity(), 0,
                                   &impl_->system),
         desc.stepHeight});
}

void PhysicsWorld::Remove(CharacterHandle handle) {
    impl_->characters.Remove(handle);
}

void PhysicsWorld::Teleport(CharacterHandle handle, const Vec3& position) {
    if (const Impl::Character* character = impl_->characters.Get(handle)) {
        character->body->SetPosition(ToJolt(position));
        character->body->SetLinearVelocity(JPH::Vec3::sZero());
    }
}

CharacterState PhysicsWorld::Move(CharacterHandle handle, const CharacterMove& move,
                                  float stepSeconds) {
    const Impl::Character* found = impl_->characters.Get(handle);
    if (found == nullptr) {
        return {};
    }
    JPH::CharacterVirtual& body = *found->body;
    const bool supported = body.GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
    const float vertical = body.GetLinearVelocity().GetY();
    JPH::Vec3 velocity = ToJolt(move.velocity);
    JPH::CharacterVirtual::ExtendedUpdateSettings update;
    update.mWalkStairsStepUp = {0.0F, found->stepHeight, 0.0F};
    if (move.floating || (supported && move.jump)) {
        update.mStickToFloorStepDown = JPH::Vec3::sZero();
    } else if (supported && vertical < 0.1F) {
        body.UpdateGroundVelocity();
        velocity.SetY(body.GetGroundVelocity().GetY() + (kGravity * stepSeconds));
    } else {
        velocity.SetY(vertical + (kGravity * stepSeconds));
        if (vertical > 0.0F) {
            update.mStickToFloorStepDown = JPH::Vec3::sZero();
        }
    }
    body.SetLinearVelocity(velocity);
    const JPH::DefaultBroadPhaseLayerFilter broadPhase(impl_->objectVsLayer, kMovingLayer);
    const JPH::DefaultObjectLayerFilter objects(impl_->objectVsObject, kMovingLayer);
    body.ExtendedUpdate(stepSeconds, JPH::Vec3(0.0F, move.floating ? 0.0F : kGravity, 0.0F), update,
                        broadPhase, objects, {}, {}, impl_->temp);

    CharacterState state;
    state.position = FromJolt(body.GetPosition());
    state.velocity = FromJolt(body.GetLinearVelocity());
    state.grounded = body.GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
    if (state.grounded) {
        state.groundNormal = FromJolt(body.GetGroundNormal());
    }
    return state;
}

std::optional<RayHit> PhysicsWorld::CastRay(const Vec3& origin, const Vec3& direction,
                                            float maxDistance) const {
    const JPH::RRayCast ray(ToJolt(origin), ToJolt(direction * maxDistance));
    JPH::RayCastResult result;
    if (!impl_->system.GetNarrowPhaseQuery().CastRay(ray, result)) {
        return std::nullopt;
    }
    RayHit hit;
    hit.distance = result.mFraction * maxDistance;
    const JPH::RVec3 point = ray.GetPointOnRay(result.mFraction);
    hit.position = FromJolt(point);
    const JPH::BodyLockRead lock(impl_->system.GetBodyLockInterface(), result.mBodyID);
    if (lock.Succeeded()) {
        const JPH::Body& body = lock.GetBody();
        hit.normal = FromJolt(body.GetWorldSpaceSurfaceNormal(result.mSubShapeID2, point));
        const JPH::uint64 packed = body.GetUserData();
        hit.body = {static_cast<std::uint32_t>(packed & 0xFFFFFFFFU),
                    static_cast<std::uint32_t>(packed >> 32U)};
    }
    return hit;
}

void PhysicsWorld::Step(float stepSeconds) {
    impl_->system.Update(stepSeconds, 1, &impl_->temp, &impl_->jobs);
}

PhysicsStats PhysicsWorld::Stats() const {
    return {impl_->system.GetNumBodies(),
            impl_->system.GetNumActiveBodies(JPH::EBodyType::RigidBody)};
}

} // namespace frontier
