#pragma once

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace frontier {

/// Index plus generation. A default-constructed handle is never valid.
template <typename Tag>
struct Handle {
    std::uint32_t index{0};
    std::uint32_t generation{0};

    [[nodiscard]] explicit operator bool() const noexcept { return generation != 0; }
    friend bool operator==(const Handle&, const Handle&) = default;
};

/// Owns values addressed by generational handles, so stale references are detected instead of
/// dereferenced. Pointers from Get stay valid only until the next Insert. Not thread-safe.
template <typename T, typename Tag>
class HandlePool {
public:
    using HandleType = Handle<Tag>;

    HandleType Insert(T value) {
        std::uint32_t index = 0;
        if (free_.empty()) {
            index = static_cast<std::uint32_t>(slots_.size());
            slots_.emplace_back();
        } else {
            index = free_.back();
            free_.pop_back();
        }
        slots_[index].value.emplace(std::move(value));
        ++live_;
        return {index, slots_[index].generation};
    }

    [[nodiscard]] T* Get(HandleType handle) noexcept {
        if (handle.index >= slots_.size()) {
            return nullptr;
        }
        Slot& slot = slots_[handle.index];
        return slot.generation == handle.generation && slot.value ? &*slot.value : nullptr;
    }

    /// Returns false when the handle is stale or was never valid.
    bool Remove(HandleType handle) {
        if (Get(handle) == nullptr) {
            return false;
        }
        Slot& slot = slots_[handle.index];
        slot.value.reset();
        if (++slot.generation == 0) {
            slot.generation = 1;
        }
        free_.push_back(handle.index);
        --live_;
        return true;
    }

    [[nodiscard]] std::size_t Size() const noexcept { return live_; }

private:
    struct Slot {
        std::optional<T> value;
        std::uint32_t generation{1};
    };

    std::vector<Slot> slots_;
    std::vector<std::uint32_t> free_;
    std::size_t live_{0};
};

} // namespace frontier
