#pragma once

#include "frontier/gameplay/models.h"
#include "frontier/graphics/renderer.h"

#include <vector>

namespace frontier {

/// Short-lived sights: smoke, sparks, dust, flashes of light and the shaking of the camera.
/// They change nothing in the game.
class Effects {
public:
    void Step(float seconds);
    void Clear();

    void Gunshot(const Vec3& muzzle, const Vec3& direction);
    /// A streak from the barrel to where the bullet ended.
    void Tracer(const Vec3& from, const Vec3& to);
    void Dust(const Vec3& at, const Vec3& direction, const Vec3& tint, int count, float speed);
    void Splash(const Vec3& at);
    void Explosion(const Vec3& at);
    void Fuse(const Vec3& at);
    /// A bolt from the clouds, and what it throws up.
    void Lightning(const Vec3& at);
    /// A billow of loose snow.
    void SnowCloud(const Vec3& at, const Vec3& velocity);
    /// Breath that shows in the cold.
    void Breath(const Vec3& at, const Vec3& velocity);
    /// A puff from the chimney of an engine.
    void Smoke(const Vec3& at, const Vec3& velocity);
    /// From wheels that are held fast on the rails.
    void Sparks(const Vec3& at, const Vec3& velocity);
    void Shake(float amount) { shake_ = std::min(1.0F, shake_ + amount); }

    void Draw(DrawList& list, std::vector<Puff>& puffs, std::vector<PointLight>& lights,
              float alpha) const;
    /// 0 to 1.
    [[nodiscard]] float Shaking() const noexcept { return shake_; }
    [[nodiscard]] std::size_t Count() const noexcept { return particles_.size(); }

private:
    struct Particle {
        bool streak{false}; ///< A bright line along the way it flies, instead of a puff.
        Vec3 position{0.0F};
        Vec3 velocity{0.0F};
        Vec3 tint{0.5F};
        Vec3 fade{0.5F}; ///< Colour at the end.
        float size{0.1F};
        float growth{0.0F}; ///< Metres a second.
        float life{1.0F};
        float age{0.0F};
        float weight{0.0F}; ///< Downward pull. Negative rises.
        float drag{0.0F};
        float opacity{1.0F};
        float glow{0.0F};
        float seed{0.0F};
    };
    /// One straight piece of a bolt.
    struct Bolt {
        Vec3 from{0.0F};
        Vec3 to{0.0F};
        float width{0.1F};
        float age{0.0F};
    };
    struct Flash {
        Vec3 position{0.0F};
        Vec3 color{1.0F};
        float reach{10.0F};
        float life{0.1F};
        float age{0.0F};
    };

    void Add(Particle particle);
    Vec3 Scatter(float amount);

    std::vector<Particle> particles_;
    std::vector<Flash> flashes_;
    std::vector<Bolt> bolts_;
    Random random_{77};
    float shake_{0.0F};
    float step_{0.0F};
};

} // namespace frontier
