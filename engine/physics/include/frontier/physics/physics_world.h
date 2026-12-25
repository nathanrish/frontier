#pragma once

#include "frontier/core/error.h"
#include "frontier/core/handle.h"
#include "frontier/core/math.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <variant>
#include <vector>

/// Physics behind a FRONTIER-owned interface (ADR-008). No Jolt types appear here.
namespace frontier {

using BodyHandle = Handle<struct BodyTag>;
using CharacterHandle = Handle<struct CharacterTag>;
using RagdollHandle = Handle<struct RagdollTag>;

struct BoxShape {
    Vec3 halfSize{0.5F};
};
/// Upright, centred on the body position.
struct CylinderShape {
    float radius{0.5F};
    float halfHeight{0.5F};
};
struct SphereShape {
    float radius{0.5F};
};
/// Upright, centred on the body position. The half height leaves out the round ends.
struct CapsuleShape {
    float radius{0.1F};
    float halfHeight{0.2F};
};
using ShapeDesc = std::variant<BoxShape, CylinderShape, SphereShape, CapsuleShape>;

struct PlacedShape {
    ShapeDesc shape;
    Vec3 position{0.0F};
    Quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
};

/// Square grid of heights with side samples along each edge. Row-major: x varies fastest.
struct HeightFieldDesc {
    Vec3 origin{0.0F};
    float spacing{1.0F};
    std::uint32_t side{0};
    std::span<const float> heights;
};

/// Immutable collision geometry, built away from the world and shareable between threads.
class StaticGeometry {
public:
    struct Data;

    StaticGeometry() = default;
    explicit StaticGeometry(std::shared_ptr<const Data> data) : data_(std::move(data)) {}
    [[nodiscard]] explicit operator bool() const noexcept { return data_ != nullptr; }
    [[nodiscard]] const Data* Get() const noexcept { return data_.get(); }

private:
    std::shared_ptr<const Data> data_;
};

struct DynamicBodyDesc {
    ShapeDesc shape;
    Vec3 position{0.0F};
    Quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    float mass{10.0F};
    float friction{0.6F};
    Vec3 velocity{0.0F};
    Vec3 spin{0.0F};   ///< Radians a second.
    bool fixed{false}; ///< Stays where it is until it is removed.
};

/// One limb of a ragdoll. Its shape hangs from the joint it shares with its parent.
struct RagdollPart {
    int parent{-1}; ///< An earlier part, or -1 for the first one.
    ShapeDesc shape;
    Vec3 joint{0.0F}; ///< World position of the joint, and of the part's transform.
    Quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    Vec3 center{0.0F}; ///< Middle of the shape, relative to the joint.
    float mass{5.0F};
    float swing{0.6F}; ///< How far the part may lean from where it started, in radians.
    float twist{0.3F};
    Vec3 velocity{0.0F};
};

struct BodyTransform {
    Vec3 position{0.0F};
    Quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
};

struct RayHit {
    Vec3 position{0.0F};
    Vec3 normal{0.0F, 1.0F, 0.0F};
    float distance{0.0F};
    BodyHandle body;
};

/// An upright capsule moved by velocity rather than by forces.
struct CharacterDesc {
    float radius{0.32F};
    float height{1.8F};
    float maxSlope{glm::radians(50.0F)};
    float stepHeight{0.4F};
    float mass{80.0F};
};

struct CharacterMove {
    Vec3 velocity{
        0.0F};        ///< Horizontal part always applies; vertical only while jumping or floating.
    bool jump{false}; ///< Takes off with velocity.y when standing on the ground.
    bool floating{false}; ///< Ignores gravity and uses velocity.y, for swimming.
};

struct CharacterState {
    Vec3 position{0.0F}; ///< Bottom of the capsule.
    Vec3 velocity{0.0F};
    Vec3 groundNormal{0.0F, 1.0F, 0.0F};
    Vec3 groundVelocity{0.0F}; ///< Of whatever they stand on, such as a train.
    bool grounded{false};
};

struct PhysicsStats {
    std::size_t bodies{0};
    std::size_t activeBodies{0};
};

/// The simulated world. Main thread only, except the static Build functions, which any thread may
/// call. Dead handles are ignored or give empty results.
class PhysicsWorld {
public:
    [[nodiscard]] static Result<std::unique_ptr<PhysicsWorld>> Create();
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    /// Joins an optional height field and any number of shapes. Requires a live PhysicsWorld.
    [[nodiscard]] static Result<StaticGeometry>
    BuildGeometry(const std::optional<HeightFieldDesc>& ground,
                  std::span<const PlacedShape> shapes);

    [[nodiscard]] Result<BodyHandle> AddStatic(const StaticGeometry& geometry);
    /// Goes where MoveTo sends it, whatever is in the way, and carries what stands on it.
    [[nodiscard]] Result<BodyHandle> AddMoving(const StaticGeometry& geometry,
                                               const BodyTransform& transform);
    /// Where a moving body should be after the next step of this length.
    void MoveTo(BodyHandle handle, const BodyTransform& transform, float stepSeconds);
    [[nodiscard]] Result<BodyHandle> AddDynamic(const DynamicBodyDesc& desc);
    void Remove(BodyHandle handle);
    [[nodiscard]] std::optional<BodyTransform> Transform(BodyHandle handle) const;
    void SetTransform(BodyHandle handle, const BodyTransform& transform);
    void AddImpulse(BodyHandle handle, const Vec3& impulse);
    /// Pushes at a place, so that the body also turns.
    void AddImpulse(BodyHandle handle, const Vec3& impulse, const Vec3& at);
    [[nodiscard]] Vec3 Velocity(BodyHandle handle) const;
    /// Throws every loose body in reach outwards and up. `speed` is what a body of `kBlastMass`
    /// gets at the centre; heavier ones get less.
    void Blast(const Vec3& center, float reach, float speed);
    static constexpr float kBlastMass = 20.0F;

    /// Limbs joined at their ends. Neighbouring limbs pass through each other.
    [[nodiscard]] Result<RagdollHandle> AddRagdoll(std::span<const RagdollPart> parts);
    void Remove(RagdollHandle handle);
    /// The body of one part, for pushing it. Invalid when there is no such part.
    [[nodiscard]] BodyHandle PartOf(RagdollHandle handle, std::size_t part) const;
    /// Where the joints of all parts are now. Empty for a dead handle.
    [[nodiscard]] std::vector<BodyTransform> Limbs(RagdollHandle handle) const;

    [[nodiscard]] Result<CharacterHandle> AddCharacter(const CharacterDesc& desc,
                                                       const Vec3& position);
    void Remove(CharacterHandle handle);
    void Teleport(CharacterHandle handle, const Vec3& position, const Vec3& velocity = Vec3{0.0F});
    CharacterState Move(CharacterHandle handle, const CharacterMove& move, float stepSeconds);

    /// What a ray can hit: everything, or only what nothing can push.
    enum class RayTargets : std::uint8_t { All, Fixed };
    /// Nearest hit along a unit direction.
    [[nodiscard]] std::optional<RayHit> CastRay(const Vec3& origin, const Vec3& direction,
                                                float maxDistance,
                                                RayTargets targets = RayTargets::All) const;
    void Step(float stepSeconds);
    [[nodiscard]] PhysicsStats Stats() const;

private:
    struct Impl;
    explicit PhysicsWorld(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace frontier
