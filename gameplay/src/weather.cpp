#include "frontier/gameplay/weather.h"

#include <algorithm>
#include <cmath>

namespace frontier {

namespace {

enum Kind : std::uint8_t { kClear, kCloudy, kRain, kStorm, kFog, kHeat, kDust, kBlizzard };
static_assert(kBlizzard + 1 == kWeatherPresets);

/// Metres a second of climb. Snow settles in half a minute and takes minutes to melt.
constexpr float kSettle = 6.0F;
constexpr float kMelt = 0.45F;

} // namespace

std::array<float, kWeatherPresets> WeatherChances(const Clock& clock, const Place& place) {
    const float temperature = Temperature(clock, {}, place);
    const float hour = static_cast<float>(clock.hour);
    const float day = Daylight(clock.hour);
    const float green = 1.0F - place.aridity;
    const bool afternoon = hour > 14.0F && hour < 22.0F;
    const bool misty = hour < 9.0F || hour > 21.0F;
    std::array<float, kWeatherPresets> chances{};
    chances[kClear] = 1.0F;
    chances[kCloudy] = 0.6F;
    chances[kRain] = 0.15F + (0.35F * green);
    chances[kStorm] = (temperature > 12.0F ? 0.28F : 0.10F) * (afternoon ? 1.8F : 0.8F);
    chances[kFog] = (misty ? 0.45F : 0.10F) * green;
    if (day > 0.5F) {
        chances[kHeat] = Smoothstep(19.0F, 30.0F, temperature) * (0.6F + place.aridity);
        chances[kDust] = Smoothstep(12.0F, 24.0F, temperature) * (0.06F + (0.9F * place.aridity));
    }
    chances[kBlizzard] = 1.2F * (1.0F - Smoothstep(-2.0F, 9.0F, temperature));
    return chances;
}

WeatherDirector::WeatherDirector(std::string_view setting, std::uint64_t seed) : random_(seed) {
    const auto& presets = WeatherPresets();
    for (std::size_t i = 0; i < presets.size(); ++i) {
        if (presets[i].name == setting) {
            target_ = i;
            automatic_ = false;
        }
    }
    current_ = from_ = presets[target_].weather;
}

void WeatherDirector::Restore(std::size_t preset) {
    if (automatic_ && preset < WeatherPresets().size()) {
        target_ = preset;
        current_ = from_ = WeatherPresets()[preset].weather;
        settled_ = false;
        change_ = 1.0F;
    }
}

void WeatherDirector::Advance() {
    from_ = current_;
    target_ = (target_ + 1) % kWeatherPresets;
    change_ = 0.0F;
    changeSeconds_ = 7.0F;
    holdSeconds_ = 200.0F;
}

void WeatherDirector::Summon(std::string_view name) {
    const auto& presets = WeatherPresets();
    const auto found = std::ranges::find(presets, name, &WeatherPreset::name);
    if (!automatic_ || found == presets.end()) {
        return;
    }
    holdSeconds_ = 420.0F;
    const auto preset = static_cast<std::size_t>(found - presets.begin());
    if (preset != target_) {
        from_ = current_;
        target_ = preset;
        change_ = 0.0F;
        changeSeconds_ = 22.0F;
    }
}

void WeatherDirector::ChooseNext(const Clock& clock, const Place& place, bool calm) {
    auto chances = WeatherChances(clock, place);
    if (calm) {
        chances[kHeat] = chances[kDust] = chances[kBlizzard] = 0.0F;
    }
    float sum = 0.0F;
    for (const float chance : chances) {
        sum += chance;
    }
    float roll = random_.Unit() * sum;
    std::size_t next = 0;
    while (next + 1 < chances.size() && roll > chances[next]) {
        roll -= chances[next];
        ++next;
    }
    from_ = current_;
    target_ = next;
    change_ = 0.0F;
    changeSeconds_ = 28.0F;
    holdSeconds_ = random_.Range(110.0F, 260.0F);
}

void WeatherDirector::StepLightning(float stepSeconds) {
    flash_ = std::max(0.0F, flash_ - (stepSeconds * 2.2F));
    if (current_.rain > 0.85F && current_.thunder > 0.5F) {
        nextFlash_ -= stepSeconds;
        if (nextFlash_ <= 0.0F) {
            // One soft flash at a time, well apart, so it stays comfortable to look at.
            flash_ = random_.Range(0.5F, 1.0F);
            nextFlash_ = random_.Range(8.0F, 20.0F);
            const bool near = random_.Unit() < 0.55F;
            strikes_ += near ? 1U : 0U;
            thunderDelay_ = near ? 0.15F : random_.Range(0.9F, 3.5F);
        }
    }
    if (thunderDelay_ >= 0.0F) {
        thunderDelay_ -= stepSeconds;
        if (thunderDelay_ < 0.0F) {
            ++thunderclaps_;
        }
    }
}

void WeatherDirector::StepGround(float stepSeconds, const Clock& clock, const Place& place) {
    // Snow lies all year only where even an ordinary afternoon stays cold.
    const float lasting = FreezingHeight({clock.day, 12.0}, {}) + 40.0F;
    const float falling = std::min(lasting, FreezingHeight(clock, current_) - 20.0F);
    const bool snows = current_.rain > 0.1F && falling < snowLine_;
    const float rain = current_.rain * (1.0F - SnowShare(Temperature(clock, current_, place)));
    if (!settled_) {
        settled_ = true;
        snowLine_ = current_.rain > 0.1F ? falling : lasting;
        wetness_ = rain;
    }
    if (snows) {
        snowLine_ = std::max(falling, snowLine_ - (kSettle * current_.rain * stepSeconds));
    } else if (snowLine_ < lasting) {
        const float thaw = 1.0F + (2.0F * std::max(0.0F, current_.warmth) / 10.0F);
        snowLine_ = std::min(lasting, snowLine_ + (kMelt * thaw * stepSeconds));
    } else {
        snowLine_ = std::max(lasting, snowLine_ - (kMelt * stepSeconds));
    }
    // Ground wets in half a minute and takes a few minutes to dry.
    const float rate = rain > wetness_ ? 1.0F / 30.0F : -1.0F / 200.0F;
    wetness_ = std::clamp(wetness_ + (rate * stepSeconds), 0.0F, 1.0F);
}

void WeatherDirector::Step(float stepSeconds, const Clock& clock, const Place& place, bool calm) {
    if (automatic_) {
        holdSeconds_ -= stepSeconds;
        if (holdSeconds_ <= 0.0F) {
            ChooseNext(clock, place, calm);
        }
    }
    change_ = std::min(1.0F, change_ + (stepSeconds / changeSeconds_));
    current_ = Blend(from_, WeatherPresets()[target_].weather, Smoothstep(0.0F, 1.0F, change_));
    gustTime_ = std::fmod(gustTime_ + stepSeconds, 3600.0F);
    StepLightning(stepSeconds);
    StepGround(stepSeconds, clock, place);
}

Vec2 WeatherDirector::Wind() const {
    // Two slow waves that rarely agree, so that gusts come at odd moments.
    const float gust = 0.72F + (0.28F * std::sin(gustTime_ * 0.83F) * std::sin(gustTime_ * 0.29F)) +
                       (0.10F * std::sin(gustTime_ * 2.7F));
    return glm::normalize(kWindDirection) * (current_.wind * gust * 14.0F);
}

std::string_view WeatherDirector::Title(float temperature) const {
    const bool snow = SnowShare(temperature) > 0.5F;
    switch (target_) {
    case kClear: return temperature < 0.0F ? "Clear and freezing" : "Clear";
    case kCloudy: return "Cloudy";
    case kRain: return snow ? "Snow" : "Rain";
    case kStorm: return snow ? "Snowstorm" : "Thunderstorm";
    case kFog: return "Fog";
    case kHeat: return temperature > 30.0F ? "Scorching heat" : "Hot, still air";
    case kDust: return "Dust storm";
    default: return snow ? "Blizzard" : "Cold gale";
    }
}

} // namespace frontier
