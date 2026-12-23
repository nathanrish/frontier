#pragma once

#include <entt/entity/registry.hpp>

#include <cstddef>
#include <utility>

namespace frontier {

/// Refers to an entity. Stays safe to hold after the entity is destroyed: it just stops being
/// alive.
struct Entity {
    entt::entity id{entt::null};
    friend bool operator==(const Entity&, const Entity&) = default;
};

/// Facade over EnTT (ADR-007), so game code never names the library. Main thread only, except that
/// jobs may read components while nothing on the main thread changes them.
class EntityWorld {
public:
    [[nodiscard]] Entity Create() { return {registry_.create()}; }
    void Destroy(Entity entity) {
        if (Alive(entity)) {
            registry_.destroy(entity.id);
        }
    }
    [[nodiscard]] bool Alive(Entity entity) const { return registry_.valid(entity.id); }
    [[nodiscard]] std::size_t Count() const {
        std::size_t count = 0;
        for ([[maybe_unused]] const auto entity : registry_.view<const entt::entity>()) {
            ++count;
        }
        return count;
    }

    /// Adds or replaces a component.
    template <typename T>
    T& Set(Entity entity, T value) {
        return registry_.emplace_or_replace<T>(entity.id, std::move(value));
    }
    template <typename T>
    void Remove(Entity entity) {
        registry_.remove<T>(entity.id);
    }
    /// Null when the entity is dead or lacks the component.
    template <typename T>
    [[nodiscard]] T* Find(Entity entity) {
        return Alive(entity) ? registry_.try_get<T>(entity.id) : nullptr;
    }
    template <typename T>
    [[nodiscard]] const T* Find(Entity entity) const {
        return Alive(entity) ? registry_.try_get<T>(entity.id) : nullptr;
    }

    /// Calls visit(Entity, Ts&...) for every entity that has all the components. The visitor may
    /// destroy only the entity it is given.
    template <typename... Ts, typename Visit>
    void Each(const Visit& visit) {
        registry_.view<Ts...>().each(
            [&visit](entt::entity id, Ts&... components) { visit(Entity{id}, components...); });
    }

private:
    entt::registry registry_;
};

} // namespace frontier
