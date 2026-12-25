#include "frontier/gameplay/scatter.h"

#include "frontier/gameplay/railway.h"

#include "frontier/gameplay/terrain_chunk.h"

#include <bit>
#include <cmath>
#include <numbers>
#include <utility>

namespace frontier {

namespace {

constexpr float kTau = 2.0F * std::numbers::pi_v<float>;

Random CellRandom(CellCoord cell, std::uint64_t salt) {
    const auto x = static_cast<std::uint64_t>(static_cast<std::uint32_t>(cell.x));
    const auto z = static_cast<std::uint64_t>(static_cast<std::uint32_t>(cell.z));
    return Random((x << 32U) ^ z ^ (salt * 0x9E3779B97F4A7C15ULL));
}

template <typename T>
void Shuffle(std::vector<T>& items, Random& random) {
    for (std::size_t i = items.size(); i > 1; --i) {
        std::swap(items[i - 1], items[random.Next() % i]);
    }
}

/// Slight variation in brightness and warmth around neutral.
std::uint32_t RandomTint(Random& random, float amount, float alpha) {
    const float light = random.Range(-amount, amount);
    const float warm = random.Range(-amount, amount) * 0.5F;
    return PackColor({0.5F + light + warm, 0.5F + light, 0.5F + light - warm}, alpha);
}

bool Clear(float x, float z, float roadMargin) {
    return (x * x) + (z * z) > 150.0F * 150.0F && TerrainField::RoadDistance(x, z) > roadMargin &&
           TerrainField::TrailDistance(x, z) > roadMargin * 0.4F &&
           Railway::Distance(x, z) > roadMargin + 2.0F;
}

} // namespace

ScatteredProps ScatterProps(const TerrainField& field, CellCoord chunk) {
    ScatteredProps props;
    Random random = CellRandom(chunk, 1);
    const auto add = [&](PropKind kind, const Vec3& position, float low, float high, float tint) {
        props[static_cast<std::size_t>(kind)].push_back({position, random.Range(0.0F, kTau),
                                                         random.Range(low, high),
                                                         RandomTint(random, tint, 1.0F)});
    };
    const Vec2 origin{static_cast<float>(chunk.x) * terrain_chunk::kSize,
                      static_cast<float>(chunk.z) * terrain_chunk::kSize};
    // Candidates on a jittered grid never crowd each other.
    const auto grid = [&](int count, const auto& visit) {
        const float cell = terrain_chunk::kSize / static_cast<float>(count);
        for (int z = 0; z < count; ++z) {
            for (int x = 0; x < count; ++x) {
                const float px = origin.x + ((static_cast<float>(x) + random.Unit()) * cell);
                const float pz = origin.y + ((static_cast<float>(z) + random.Unit()) * cell);
                visit(px, pz, random.Unit());
            }
        }
    };

    grid(19, [&](float x, float z, float chance) {
        const float forest = field.Forest(x, z);
        const float aridity = field.Aridity(x, z);
        const bool cactus = aridity > 0.6F && chance > 0.955F;
        if ((chance > (forest * 0.92F) + 0.012F && !cactus) || !Clear(x, z, 9.0F)) {
            return;
        }
        const Vec3 position = field.Ground(x, z);
        const float slope = field.Normal(x, z).y;
        if (position.y < 1.6F || position.y > 235.0F || slope < 0.78F) {
            return;
        }
        if (cactus) {
            add(PropKind::Cactus, position, 0.8F, 1.35F, 0.08F);
        } else if (aridity > 0.5F || chance < 0.006F) {
            add(PropKind::DeadTree, position, 0.8F, 1.3F, 0.08F);
        } else {
            const float cool =
                Smoothstep(18.0F, 34.0F, position.y) + (0.6F * Noise(x / 120.0F, z / 120.0F, 81));
            add(cool > 0.35F ? PropKind::Pine : PropKind::Oak, position, 0.75F, 1.35F, 0.10F);
        }
    });
    grid(7, [&](float x, float z, float chance) {
        const Vec3 position = field.Ground(x, z);
        const float steep = 1.0F - field.Normal(x, z).y;
        const float likely = 0.08F + (0.10F * field.Aridity(x, z)) + (steep * 1.2F);
        if (chance < likely && Clear(x, z, 8.0F) && steep < 0.45F && position.y > -1.0F) {
            add(PropKind::Boulder, position, 0.5F, 2.1F, 0.10F);
        }
    });
    grid(20, [&](float x, float z, float chance) {
        const float likely = 0.16F + (0.20F * field.Aridity(x, z));
        if (chance > likely || !Clear(x, z, 5.0F)) {
            return;
        }
        const Vec3 position = field.Ground(x, z);
        if (position.y > 1.2F && position.y < 170.0F && field.Normal(x, z).y > 0.8F) {
            add(PropKind::Shrub, position, 0.6F, 1.4F, 0.14F);
        }
    });
    for (std::vector<PropPlacement>& list : props) {
        Shuffle(list, random);
    }
    return props;
}

PropCollider ColliderFor(PropKind kind) {
    switch (kind) {
    case PropKind::Pine: return {0.32F, 5.0F};
    case PropKind::Oak: return {0.42F, 4.0F};
    case PropKind::DeadTree: return {0.28F, 4.0F};
    case PropKind::Cactus: return {0.32F, 3.0F};
    case PropKind::Boulder: return {0.95F, 1.1F};
    case PropKind::Shrub:
    case PropKind::Count: break;
    }
    return {};
}

std::vector<Instance> ScatterGrass(const TerrainField& field, CellCoord cell) {
    constexpr int kPerSide = 40;
    constexpr float kSpacing = kGrassCellSize / static_cast<float>(kPerSide);
    Random random = CellRandom(cell, 2);
    const Vec2 origin{static_cast<float>(cell.x) * kGrassCellSize,
                      static_cast<float>(cell.z) * kGrassCellSize};
    // Whole cells of desert or river hold no grass; find that out cheaply.
    const float middleX = origin.x + (kGrassCellSize * 0.5F);
    const float middleZ = origin.y + (kGrassCellSize * 0.5F);
    std::vector<Instance> grass;
    if (field.Aridity(middleX, middleZ) > 0.97F) {
        return grass;
    }
    for (int z = 0; z < kPerSide; ++z) {
        for (int x = 0; x < kPerSide; ++x) {
            const float px = origin.x + ((static_cast<float>(x) + random.Unit()) * kSpacing);
            const float pz = origin.y + ((static_cast<float>(z) + random.Unit()) * kSpacing);
            const float chance = random.Unit();
            const float cover =
                Smoothstep(-0.85F, 0.0F, FractalNoise(px / 34.0F, pz / 34.0F, 2, 91));
            const float townDistance = std::sqrt((px * px) + (pz * pz));
            const float open = cover * (1.0F - field.Aridity(px, pz)) *
                               Smoothstep(60.0F, 120.0F, townDistance) *
                               Smoothstep(3.0F, 7.0F, TerrainField::RoadDistance(px, pz)) *
                               Smoothstep(1.1F, 2.8F, TerrainField::TrailDistance(px, pz));
            if (chance > open) {
                continue;
            }
            const Vec3 position = field.Ground(px, pz);
            if (position.y < 1.3F || position.y > 150.0F) {
                continue;
            }
            Instance instance;
            instance.position = position;
            const float size = random.Range(0.55F, 1.15F) * (0.6F + (0.4F * cover));
            instance.scale = Vec3{size * 1.2F, size, size * 1.2F};
            instance.SetRotation(YawRotation(random.Range(0.0F, kTau)));
            instance.tint = RandomTint(random, 0.11F, 0.0F);
            grass.push_back(instance);
        }
    }
    Shuffle(grass, random);
    return grass;
}

Instance ToInstance(const PropPlacement& placement) {
    Instance instance;
    instance.position = placement.position;
    instance.scale = Vec3{placement.scale};
    instance.SetRotation(YawRotation(placement.yaw));
    instance.tint = placement.tint;
    return instance;
}

int ShapeAt(PropKind kind, const PropPlacement& placement) {
    // Of the place, not of the random numbers, so that adding a shape moves nothing.
    const auto x = std::bit_cast<std::uint32_t>(placement.position.x);
    const auto z = std::bit_cast<std::uint32_t>(placement.position.z);
    const std::uint32_t mixed = ((x * 0x9E3779B1U) ^ z) * 0x85EBCA77U;
    return static_cast<int>((mixed >> 16U) % static_cast<std::uint32_t>(ShapesOf(kind)));
}

} // namespace frontier
