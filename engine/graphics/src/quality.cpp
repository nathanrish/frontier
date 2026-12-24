#include "frontier/graphics/quality.h"

#include <algorithm>
#include <array>

namespace frontier {

namespace {

constexpr double kBudgetMs = 1000.0 / 60.0;
constexpr std::array kTiers{QualityTier::Low, QualityTier::Medium, QualityTier::High,
                            QualityTier::Ultra};

QualityTier Step(QualityTier tier, int direction) {
    const int index = std::clamp(static_cast<int>(tier) + direction, 0, 3);
    return static_cast<QualityTier>(index);
}

} // namespace

std::string_view ToString(QualityTier tier) noexcept {
    switch (tier) {
    case QualityTier::Low: return "low";
    case QualityTier::Medium: return "medium";
    case QualityTier::High: return "high";
    case QualityTier::Ultra: return "ultra";
    }
    return "unknown";
}

std::optional<QualityTier> ParseQualityTier(std::string_view text) noexcept {
    const auto found =
        std::ranges::find_if(kTiers, [text](QualityTier tier) { return ToString(tier) == text; });
    return found == kTiers.end() ? std::nullopt : std::optional(*found);
}

QualitySettings SettingsFor(QualityTier tier) noexcept {
    switch (tier) {
    case QualityTier::Low: return {1024, 90.0F, 450.0F, 0.35F, 35.0F, 0.8F, 0.0F, false};
    case QualityTier::Medium: return {1024, 140.0F, 650.0F, 0.6F, 55.0F, 1.0F, 30.0F, true};
    case QualityTier::High: return {2048, 220.0F, 900.0F, 0.85F, 80.0F, 1.0F, 60.0F, true};
    case QualityTier::Ultra: return {2048, 320.0F, 1250.0F, 1.0F, 110.0F, 1.0F, 90.0F, true};
    }
    return {};
}

AdaptiveQuality::AdaptiveQuality(std::optional<QualityTier> fixed)
    : fixed_(fixed), tier_(fixed.value_or(QualityTier::Medium)) {}

void AdaptiveQuality::Update(double frameMs, double cpuMs, double gpuMs) noexcept {
    // Skip hitches such as tab switches; they say nothing about sustained load.
    if (frameMs <= 0.0 || frameMs > 250.0) {
        return;
    }
    if (settle_ > 0) {
        --settle_;
        return;
    }
    // Vsync hides headroom, so prefer measured work. Without GPU timing, a frame rate at the
    // budget is treated as moderately loaded: good enough to stay, not a reason to climb far.
    double load = std::max(cpuMs, gpuMs) / kBudgetMs;
    if (frameMs > kBudgetMs * 1.15) {
        load = std::max(load, frameMs / kBudgetMs);
    } else if (gpuMs < 0.0) {
        load = std::max(load, 0.6);
    }
    sum_ += load;
    if (++samples_ >= kWindow) {
        Decide(sum_ / samples_);
        sum_ = 0.0;
        samples_ = 0;
    }
}

void AdaptiveQuality::Decide(double load) noexcept {
    tierBan_ = std::max(0, tierBan_ - 1);
    if (load > 0.92) {
        calmWindows_ = 0;
        if (scale_ > 0.7F || (fixed_ && scale_ > kMinScale) ||
            (tier_ == QualityTier::Low && scale_ > kMinScale)) {
            scale_ = std::max(kMinScale, scale_ - (load > 1.3 ? 0.2F : 0.1F));
            settle_ = 10;
        } else if (!fixed_ && tier_ != QualityTier::Low) {
            bannedTier_ = tier_;
            tierBan_ = 80; // About a minute.
            tier_ = Step(tier_, -1);
            scale_ = 0.9F;
            settle_ = 90;
        }
        return;
    }
    if (load > 0.55) {
        calmWindows_ = 0;
        return;
    }
    if (++calmWindows_ < 3) {
        return;
    }
    calmWindows_ = 0;
    if (scale_ < 1.0F) {
        scale_ = std::min(1.0F, scale_ + 0.1F);
        settle_ = 10;
        return;
    }
    const QualityTier next = Step(tier_, 1);
    if (!fixed_ && next != tier_ && !(tierBan_ > 0 && next >= bannedTier_)) {
        tier_ = next;
        settle_ = 90;
    }
}

} // namespace frontier
