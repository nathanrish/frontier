#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace frontier {

enum class QualityTier : std::uint8_t { Low, Medium, High, Ultra };

[[nodiscard]] std::string_view ToString(QualityTier tier) noexcept;
[[nodiscard]] std::optional<QualityTier> ParseQualityTier(std::string_view text) noexcept;

struct QualitySettings {
    std::uint32_t shadowMapSize{1024}; ///< Per cascade.
    float shadowDistance{150.0F};
    float viewDistance{600.0F};    ///< Radius of streamed terrain, in metres.
    float vegetationDensity{0.6F}; ///< Fraction of generated instances drawn.
    float grassDistance{60.0F};
    float maxRenderScale{1.0F}; ///< Relative to the surface, before dynamic scaling.
    float detailDistance{0.0F}; ///< Reach of fine surface patterns; 0 turns them off.
    bool lightEffects{false};   ///< Contact shading, light shafts and bloom.
};

[[nodiscard]] QualitySettings SettingsFor(QualityTier tier) noexcept;

/// Chooses the quality tier and render scale from measured frame times (ADR-005). GPU names are
/// never used. It lowers the render scale first and the tier second, and raises them in the
/// opposite order. A tier that proved too slow is not tried again for a while.
class AdaptiveQuality {
public:
    /// With a fixed tier, only the render scale adapts.
    explicit AdaptiveQuality(std::optional<QualityTier> fixed);

    /// Call once per frame. gpuMs may be negative when it is not measured.
    void Update(double frameMs, double cpuMs, double gpuMs) noexcept;

    [[nodiscard]] QualityTier Tier() const noexcept { return tier_; }
    [[nodiscard]] float RenderScale() const noexcept { return scale_; }

private:
    void Decide(double load) noexcept;

    static constexpr int kWindow = 45;
    static constexpr float kMinScale = 0.5F;

    std::optional<QualityTier> fixed_;
    QualityTier tier_;
    float scale_{1.0F};
    double sum_{0.0};
    int samples_{0};
    int settle_{60};
    int calmWindows_{0};
    int tierBan_{0};
    QualityTier bannedTier_{QualityTier::Ultra};
};

} // namespace frontier
