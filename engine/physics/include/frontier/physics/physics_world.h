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
using ShapeDesc = std::variant<BoxShape, CylinderShape, SphereShape>;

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
    [[nodiscard]] Result<BodyHandle> AddDynamic(const DynamicBodyDesc& desc);
    void Remove(BodyHandle handle);
    [[nodiscard]] std::optional<BodyTransform> Transform(BodyHandle handle) const;
    void SetTransform(BodyHandle handle, const BodyTransform& transform);
    void AddImpulse(BodyHandle handle, const Vec3& impulse);

    [[nodiscard]] Result<CharacterHandle> AddCharacter(const CharacterDesc& desc,
                                                       const Vec3& position);
    void Remove(CharacterHandle handle);
    void Teleport(CharacterHandle handle, const Vec3& position);
    CharacterState Move(CharacterHandle handle, const CharacterMove& move, float stepSeconds);

    /// Nearest hit along a unit direction.
    [[nodiscard]] std::optional<RayHit> CastRay(const Vec3& origin, const Vec3& direction,
                                                float maxDistance) const;
    void Step(float stepSeconds);
    [[nodiscard]] PhysicsStats Stats() const;

private:
    struct Impl;
    explicit PhysicsWorld(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace frontier
