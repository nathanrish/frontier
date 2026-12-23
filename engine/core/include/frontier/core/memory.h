#pragma once

#include <atomic>
#include <cstddef>
#include <memory>

namespace frontier {

struct AllocatorStats {
    std::size_t bytesInUse{0};
    std::size_t highWaterBytes{0};
    std::size_t liveAllocations{0};
};

/// Allocator contract. Allocate returns nullptr on failure and never throws. Alignment must be a
/// power of two. Deallocate must receive the size that was passed to Allocate.
class IAllocator {
public:
    IAllocator() = default;
    IAllocator(const IAllocator&) = delete;
    IAllocator& operator=(const IAllocator&) = delete;
    virtual ~IAllocator() = default;

    [[nodiscard]] virtual void* Allocate(std::size_t size, std::size_t alignment) noexcept = 0;
    virtual void Deallocate(void* pointer, std::size_t size) noexcept = 0;
    [[nodiscard]] virtual AllocatorStats Stats() const noexcept = 0;
};

/// Persistent allocator over the system heap, with tracking. Thread-safe.
class SystemAllocator final : public IAllocator {
public:
    [[nodiscard]] void* Allocate(std::size_t size, std::size_t alignment) noexcept override;
    void Deallocate(void* pointer, std::size_t size) noexcept override;
    [[nodiscard]] AllocatorStats Stats() const noexcept override;

private:
    std::atomic<std::size_t> inUse_{0};
    std::atomic<std::size_t> highWater_{0};
    std::atomic<std::size_t> live_{0};
};

/// Bump allocator over one block taken from a parent. Serves as the frame allocator (Reset once per
/// frame) and as a scoped stack allocator (GetMarker/Rewind). Not thread-safe. Never runs
/// destructors. The parent must outlive it.
class LinearAllocator final : public IAllocator {
public:
    using Marker = std::size_t;

    LinearAllocator(IAllocator& parent, std::size_t capacity) noexcept;
    ~LinearAllocator() override;

    [[nodiscard]] void* Allocate(std::size_t size, std::size_t alignment) noexcept override;
    /// No-op: memory is reclaimed by Reset or Rewind.
    void Deallocate(void* pointer, std::size_t size) noexcept override;
    [[nodiscard]] AllocatorStats Stats() const noexcept override;

    void Reset() noexcept;
    [[nodiscard]] Marker GetMarker() const noexcept { return offset_; }
    void Rewind(Marker marker) noexcept;
    [[nodiscard]] std::size_t Capacity() const noexcept { return capacity_; }

private:
    IAllocator& parent_;
    std::byte* block_;
    std::size_t capacity_;
    std::size_t offset_{0};
    std::size_t highWater_{0};
    std::size_t live_{0};
};

/// Fixed-size block allocator over one block taken from a parent. Not thread-safe. The parent must
/// outlive it.
class PoolAllocator final : public IAllocator {
public:
    PoolAllocator(IAllocator& parent, std::size_t blockSize, std::size_t blockCount) noexcept;
    ~PoolAllocator() override;

    /// Fails when size exceeds the block size, or alignment exceeds alignof(std::max_align_t).
    [[nodiscard]] void* Allocate(std::size_t size, std::size_t alignment) noexcept override;
    void Deallocate(void* pointer, std::size_t size) noexcept override;
    [[nodiscard]] AllocatorStats Stats() const noexcept override;

private:
    struct FreeNode {
        FreeNode* next;
    };

    IAllocator& parent_;
    std::size_t blockSize_;
    std::size_t blockCount_;
    std::byte* block_;
    FreeNode* free_{nullptr};
    std::size_t live_{0};
    std::size_t highWater_{0};
};

} // namespace frontier
