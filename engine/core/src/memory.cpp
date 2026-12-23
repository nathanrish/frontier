#include "frontier/core/memory.h"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <new>

#if defined(_WIN32)
#include <malloc.h>
#endif

namespace frontier {

namespace {

void* AlignedAllocate(std::size_t size, std::size_t alignment) noexcept {
#if defined(_WIN32)
    return _aligned_malloc(size, alignment);
#else
    // std::aligned_alloc requires the size to be a multiple of the alignment.
    const std::size_t rounded = (size + alignment - 1) & ~(alignment - 1);
    return rounded < size ? nullptr : std::aligned_alloc(alignment, rounded);
#endif
}

void AlignedFree(void* pointer) noexcept {
#if defined(_WIN32)
    _aligned_free(pointer);
#else
    std::free(pointer);
#endif
}

std::size_t PoolStride(std::size_t blockSize) noexcept {
    constexpr std::size_t kAlign = alignof(std::max_align_t);
    const std::size_t atLeast = std::max(blockSize, sizeof(void*));
    return (atLeast + kAlign - 1) & ~(kAlign - 1);
}

} // namespace

void* SystemAllocator::Allocate(std::size_t size, std::size_t alignment) noexcept {
    if (size == 0 || !std::has_single_bit(alignment)) {
        return nullptr;
    }
    void* pointer = AlignedAllocate(size, std::max(alignment, sizeof(void*)));
    if (pointer == nullptr) {
        return nullptr;
    }
    const std::size_t now = inUse_.fetch_add(size) + size;
    std::size_t high = highWater_.load();
    while (now > high && !highWater_.compare_exchange_weak(high, now)) {
    }
    live_.fetch_add(1);
    return pointer;
}

void SystemAllocator::Deallocate(void* pointer, std::size_t size) noexcept {
    if (pointer == nullptr) {
        return;
    }
    AlignedFree(pointer);
    inUse_.fetch_sub(size);
    live_.fetch_sub(1);
}

AllocatorStats SystemAllocator::Stats() const noexcept {
    return {inUse_.load(), highWater_.load(), live_.load()};
}

LinearAllocator::LinearAllocator(IAllocator& parent, std::size_t capacity) noexcept
    : parent_(parent),
      block_(static_cast<std::byte*>(parent.Allocate(capacity, alignof(std::max_align_t)))),
      capacity_(block_ == nullptr ? 0 : capacity) {}

LinearAllocator::~LinearAllocator() {
    if (block_ != nullptr) {
        parent_.Deallocate(block_, capacity_);
    }
}

void* LinearAllocator::Allocate(std::size_t size, std::size_t alignment) noexcept {
    if (block_ == nullptr || size == 0 || !std::has_single_bit(alignment)) {
        return nullptr;
    }
    const auto address = reinterpret_cast<std::uintptr_t>(block_ + offset_);
    const std::size_t padding = (alignment - (address & (alignment - 1))) & (alignment - 1);
    const std::size_t available = capacity_ - offset_;
    if (padding > available || size > available - padding) {
        return nullptr;
    }
    std::byte* result = block_ + offset_ + padding;
    offset_ += padding + size;
    highWater_ = std::max(highWater_, offset_);
    ++live_;
    return result;
}

void LinearAllocator::Deallocate(void* /*pointer*/, std::size_t /*size*/) noexcept {}

AllocatorStats LinearAllocator::Stats() const noexcept {
    return {offset_, highWater_, live_};
}

void LinearAllocator::Reset() noexcept {
    offset_ = 0;
    live_ = 0;
}

void LinearAllocator::Rewind(Marker marker) noexcept {
    assert(marker <= offset_);
    offset_ = std::min(marker, offset_);
}

PoolAllocator::PoolAllocator(IAllocator& parent, std::size_t blockSize,
                             std::size_t blockCount) noexcept
    : parent_(parent), blockSize_(PoolStride(blockSize)), blockCount_(blockCount),
      block_(static_cast<std::byte*>(
          parent.Allocate(blockSize_ * blockCount, alignof(std::max_align_t)))) {
    if (block_ == nullptr) {
        blockCount_ = 0;
        return;
    }
    for (std::size_t i = blockCount_; i > 0; --i) {
        free_ = ::new (block_ + ((i - 1) * blockSize_)) FreeNode{free_};
    }
}

PoolAllocator::~PoolAllocator() {
    assert(live_ == 0 && "pool destroyed with live allocations");
    if (block_ != nullptr) {
        parent_.Deallocate(block_, blockSize_ * blockCount_);
    }
}

void* PoolAllocator::Allocate(std::size_t size, std::size_t alignment) noexcept {
    if (free_ == nullptr || size == 0 || size > blockSize_ || !std::has_single_bit(alignment) ||
        alignment > alignof(std::max_align_t)) {
        return nullptr;
    }
    FreeNode* node = free_;
    free_ = node->next;
    ++live_;
    highWater_ = std::max(highWater_, live_);
    return node;
}

void PoolAllocator::Deallocate(void* pointer, std::size_t /*size*/) noexcept {
    if (pointer == nullptr) {
        return;
    }
    assert(live_ > 0);
    free_ = ::new (pointer) FreeNode{free_};
    --live_;
}

AllocatorStats PoolAllocator::Stats() const noexcept {
    return {live_ * blockSize_, highWater_ * blockSize_, live_};
}

} // namespace frontier
