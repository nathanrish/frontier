#include "frontier/gameplay/weather.h"

#include <array>

namespace frontier {

WeatherDirector::WeatherDirector(std::string_view setting, std::uint64_t seed) : random_(seed) {
    const auto& presets = WeatherPresets();
    for (std::size_t i = 0; i < presets.size(); ++i) {
        if (presets[i].name == setting) {
            target_ = i;
            automatic_ = false;
        }
    }
    current_ = from_ = presets[target_].weather;
    wetness_ = current_.rain;
}

void WeatherDirector::Restore(std::size_t preset) {
    if (automatic_ && preset < WeatherPresets().size()) {
        target_ = preset;
        current_ = from_ = WeatherPresets()[preset].weather;
        wetness_ = current_.rain;
        change_ = 1.0F;
    }
}

void WeatherDirector::ChooseNext() {
    // Chance of each preset, in order: clear, cloudy, rain, storm, fog.
    constexpr std::array kChances{0.42F, 0.25F, 0.16F, 0.08F, 0.09F};
    float roll = random_.Unit();
    std::size_t next = 0;
    while (next + 1 < kChances.size() && roll > kChances[next]) {
        roll -= kChances[next];
        ++next;
    }
    from_ = current_;
    target_ = next;
    change_ = 0.0F;
    holdSeconds_ = random_.Range(110.0F, 260.0F);
}

void WeatherDirector::Step(float stepSeconds) {
    if (automatic_) {
        holdSeconds_ -= stepSeconds;
        if (holdSeconds_ <= 0.0F) {
            ChooseNext();
        }
    }
    change_ = std::min(1.0F, change_ + (stepSeconds / kChangeSeconds));
    current_ = Blend(from_, WeatherPresets()[target_].weather, Smoothstep(0.0F, 1.0F, change_));
    // Ground wets in half a minute and takes a few minutes to dry.
    const float rate = current_.rain > wetness_ ? 1.0F / 30.0F : -1.0F / 200.0F;
    wetness_ = std::clamp(wetness_ + (rate * stepSeconds), 0.0F, 1.0F);

    flash_ = std::max(0.0F, flash_ - (stepSeconds * 2.2F));
    if (current_.rain > 0.85F) {
        nextFlash_ -= stepSeconds;
        if (nextFlash_ <= 0.0F) {
            // One soft flash at a time, well apart, so it stays comfortable to look at.
            flash_ = random_.Range(0.5F, 1.0F);
            nextFlash_ = random_.Range(9.0F, 26.0F);
            thunderDelay_ = random_.Range(0.6F, 3.5F);
        }
    }
    if (thunderDelay_ >= 0.0F) {
        thunderDelay_ -= stepSeconds;
        if (thunderDelay_ < 0.0F) {
            ++thunderclaps_;
        }
    }
}

} // namespace frontier
