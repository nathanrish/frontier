#include "frontier/gameplay/avalanche.h"

#include <algorithm>
#include <cmath>

namespace frontier {

namespace {

constexpr float kFastest = 24.0F;
constexpr float kDepth = 15.0F;    ///< From the front of the snow to its tail.
constexpr float kLumpsEnd = 0.45F; ///< Lumps break off along this part of the way.

} // namespace

void Avalanche::Prepare(const std::optional<SnowSlope>& slope) {
    slope_ = slope;
    moving_ = false;
    front_ = speed_ = due_ = 0.0F;
}

bool Avalanche::Shake(const Vec3& blast) {
    if (!slope_ || moving_ || front_ > 0.0F || blast.y < slope_->lowest ||
        glm::distance(blast, slope_->weakest) > slope_->reach) {
        return false;
    }
    moving_ = true;
    speed_ = 5.0F;
    return true;
}

Vec3 Avalanche::At(const SnowSlope& slope, float along, float across) const {
    const Vec2 aside{-slope.direction.y, slope.direction.x};
    const Vec2 at = slope.top + (slope.direction * along) + (aside * across);
    return field_->Ground(at.x, at.y);
}

void Avalanche::Step(PhysicsWorld& physics, Wreckage& wreckage, Effects& effects, float seconds) {
    if (!moving_ || !slope_) {
        return;
    }
    const float share = front_ / slope_->length;
    // Gathers speed all the way down, and runs out on the flat ground below.
    speed_ = share < 0.8F ? std::min(kFastest, speed_ + (9.0F * seconds))
                          : std::max(6.0F, speed_ - (26.0F * seconds));
    front_ += speed_ * seconds;
    if (front_ >= slope_->length) {
        moving_ = false;
        return;
    }
    effects.Shake(1.7F * seconds); // About as fast as shaking fades.
    const Vec3 down{slope_->direction.x, 0.0F, slope_->direction.y};
    due_ += seconds * 60.0F;
    while (due_ >= 1.0F) {
        due_ -= 1.0F;
        const float across = random_.Range(-slope_->halfWidth, slope_->halfWidth);
        const Vec3 at = At(*slope_, std::max(0.0F, front_ - random_.Range(0.0F, 7.0F)), across);
        effects.SnowCloud(at + Vec3{0.0F, 1.2F, 0.0F},
                          (down * speed_ * random_.Range(0.45F, 0.95F)) +
                              Vec3{0.0F, random_.Range(1.0F, 5.0F), 0.0F});
        if (share < kLumpsEnd && random_.Unit() < 0.42F) {
            const float size = random_.Range(0.7F, 2.3F);
            const BodyTransform start{at + Vec3{0.0F, size * 0.6F, 0.0F},
                                      YawRotation(random_.Range(-3.0F, 3.0F))};
            wreckage.Add({.kind = ThingKind::Snow,
                          .current = start,
                          .previous = start,
                          .size = Vec3{size},
                          .life = random_.Range(24.0F, 45.0F),
                          .velocity = (down * speed_) + Vec3{0.0F, 1.5F, 0.0F},
                          .spin = {random_.Range(-4.0F, 4.0F), 0.0F, random_.Range(-4.0F, 4.0F)}});
        }
    }
    wreckage.Sweep(physics, [this](const Vec3& at) { return Push(at); });
}

Vec3 Avalanche::Push(const Vec3& at) const {
    if (!moving_ || !slope_) {
        return Vec3{0.0F};
    }
    const Vec2 offset = Vec2{at.x, at.z} - slope_->top;
    const float along = glm::dot(offset, slope_->direction);
    const float across = (offset.y * slope_->direction.x) - (offset.x * slope_->direction.y);
    if (along > front_ + 1.0F || along < front_ - kDepth || std::abs(across) > slope_->halfWidth ||
        at.y > field_->Height(at.x, at.z) + 5.0F) {
        return Vec3{0.0F};
    }
    return Vec3{slope_->direction.x * speed_ * 0.75F, 4.0F, slope_->direction.y * speed_ * 0.75F};
}

} // namespace frontier
