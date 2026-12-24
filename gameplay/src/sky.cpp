#include "frontier/gameplay/sky.h"

#include <cmath>
#include <numbers>

namespace frontier {

const std::array<WeatherPreset, kWeatherPresets>& WeatherPresets() {
    static constexpr std::array<WeatherPreset, kWeatherPresets> kPresets{
        {{"clear", {.clouds = 0.12F, .wind = 0.25F}},
         {"cloudy", {.clouds = 0.62F, .fog = 0.08F, .wind = 0.45F, .warmth = -3.0F}},
         {"rain", {.clouds = 0.88F, .rain = 0.6F, .fog = 0.25F, .wind = 0.6F, .warmth = -6.0F}},
         {"storm",
          {.clouds = 1.0F,
           .rain = 1.0F,
           .fog = 0.35F,
           .wind = 1.0F,
           .thunder = 1.0F,
           .warmth = -7.0F}},
         {"fog", {.clouds = 0.55F, .fog = 1.0F, .wind = 0.08F, .warmth = -4.0F}},
         {"heat", {.clouds = 0.02F, .wind = 0.10F, .warmth = 14.0F}},
         {"dust", {.clouds = 0.20F, .wind = 1.25F, .dust = 1.0F, .warmth = 3.0F}},
         {"blizzard",
          {.clouds = 1.0F, .rain = 1.0F, .fog = 1.55F, .wind = 1.30F, .warmth = -29.0F}}}};
    return kPresets;
}

Weather Blend(const Weather& from, const Weather& to, float amount) {
    return {.clouds = std::lerp(from.clouds, to.clouds, amount),
            .rain = std::lerp(from.rain, to.rain, amount),
            .fog = std::lerp(from.fog, to.fog, amount),
            .wind = std::lerp(from.wind, to.wind, amount),
            .dust = std::lerp(from.dust, to.dust, amount),
            .thunder = std::lerp(from.thunder, to.thunder, amount),
            .warmth = std::lerp(from.warmth, to.warmth, amount)};
}

Environment EvaluateEnvironment(double hour, const Weather& weather, double seconds,
                                float wetness) {
    const auto angle = static_cast<float>((hour - 6.0) / 12.0 * std::numbers::pi);
    const Vec3 sun = glm::normalize(Vec3{std::cos(angle), std::sin(angle), 0.38F});
    const Vec3 moon = glm::normalize(Vec3{-std::cos(angle), -std::sin(angle), 0.30F});
    const float day = Smoothstep(-0.12F, 0.22F, sun.y);
    const float low = (1.0F - Smoothstep(0.05F, 0.42F, sun.y)) * Smoothstep(-0.20F, 0.0F, sun.y);
    const float cover = weather.clouds;

    Environment env;
    const float sunStrength = Smoothstep(-0.02F, 0.14F, sun.y);
    if (sunStrength > 0.0F) {
        env.toSun = sun;
        const Vec3 warm{3.3F, 1.55F, 0.62F};
        const Vec3 white{3.3F, 3.0F, 2.55F};
        env.sunColor = glm::mix(warm, white, Smoothstep(0.03F, 0.42F, sun.y)) * sunStrength;
        env.discColor = env.sunColor * 9.0F;
    } else {
        env.toSun = moon;
        env.sunColor = Vec3{0.085F, 0.115F, 0.180F} * Smoothstep(0.02F, 0.25F, moon.y);
        env.discColor = Vec3{1.1F, 1.15F, 1.2F};
    }
    env.sunColor *= 1.0F - (0.25F * cover);

    env.skyZenith = glm::mix(Vec3{0.0035F, 0.0060F, 0.0160F}, Vec3{0.085F, 0.215F, 0.520F}, day);
    env.skyHorizon = glm::mix(Vec3{0.0110F, 0.0165F, 0.0330F}, Vec3{0.480F, 0.600F, 0.740F}, day);
    env.skyHorizon = glm::mix(env.skyHorizon, Vec3{0.780F, 0.370F, 0.165F}, low * 0.62F);
    env.skyZenith = glm::mix(env.skyZenith, Vec3{0.110F, 0.120F, 0.270F}, low * 0.45F);
    // Under cloud, the sky turns to an even, darker grey.
    const float grey = Smoothstep(0.3F, 1.0F, cover);
    const float level = glm::dot(env.skyHorizon, Vec3{0.3F, 0.5F, 0.2F});
    const float gloom = 1.0F - (0.45F * weather.rain);
    env.skyZenith = glm::mix(env.skyZenith, Vec3{0.62F, 0.66F, 0.72F} * level * gloom, grey * 0.9F);
    env.skyHorizon =
        glm::mix(env.skyHorizon, Vec3{0.92F, 0.95F, 1.0F} * level * gloom, grey * 0.85F);
    // Airborne dust takes the blue out of everything.
    const float dusty = weather.dust * 0.94F;
    const Vec3 tan = Vec3{1.18F, 0.80F, 0.47F} * glm::dot(env.skyHorizon, Vec3{0.3F, 0.5F, 0.2F});
    env.skyZenith = glm::mix(env.skyZenith, tan * 0.80F, dusty);
    env.skyHorizon = glm::mix(env.skyHorizon, tan, dusty);
    env.sunColor *= glm::mix(Vec3{1.0F}, Vec3{0.62F, 0.42F, 0.26F}, dusty);
    // In great heat the sky pales and the light hardens.
    const float scorch = std::clamp(weather.warmth / 14.0F, 0.0F, 1.0F) * day * (1.0F - dusty);
    env.skyHorizon = glm::mix(env.skyHorizon, Vec3{0.86F, 0.80F, 0.66F}, scorch * 0.55F);
    env.sunColor *= 1.0F + (0.14F * scorch);

    env.ambientGround = glm::mix(Vec3{0.008F, 0.009F, 0.012F}, Vec3{0.190F, 0.150F, 0.105F}, day);
    env.ambientGround += Vec3{0.105F, 0.080F, 0.070F} * low;

    const float night = 1.0F - Smoothstep(-0.32F, -0.12F, sun.y);
    env.stars = night * (1.0F - cover) * 0.8F;
    env.cloudCover = cover;
    env.wetness = wetness;
    const float mist = 0.35F * low;
    env.fogDensity = 0.00022F + (0.00025F * mist) + (0.0007F * weather.rain) +
                     (0.0085F * weather.fog * weather.fog) +
                     (0.030F * weather.dust * weather.dust) + (0.0003F * scorch);
    // Fog lies in the valleys. Driven snow reaches all the way up the mountains.
    const float driven = std::clamp(weather.warmth / -29.0F, 0.0F, 1.0F) * weather.rain;
    env.fogFalloff = std::lerp(0.010F + (0.012F * weather.fog), 0.003F, driven);
    // Eyes adapt quickly after sunset, before the moon gives any light.
    env.exposure = std::lerp(std::lerp(1.9F, 2.6F, night), 0.62F, std::sqrt(day));
    env.saturation = 1.08F - (0.22F * weather.rain) - (0.10F * scorch);
    env.shimmer = scorch;
    env.wind = kWindDirection * (0.15F + (0.95F * weather.wind));
    env.timeSeconds = static_cast<float>(std::fmod(seconds, 36000.0));
    return env;
}

} // namespace frontier
