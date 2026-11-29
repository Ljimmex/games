#pragma once

// Frame-synchronization bookkeeping (VK-03), deliberately free of Vulkan types
// so it can be unit-tested headlessly.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace ski::render {

/// Round-robin slot ring for N frames in flight.
/// Slot N is reused only after its fence was waited on, so the ring itself
/// stays trivial: it only tracks which slot is next and how many frames were
/// submitted in total.
class FrameRing {
public:
    explicit constexpr FrameRing(uint32_t frames_in_flight = 2) noexcept
        : m_count(frames_in_flight == 0 ? 1u : frames_in_flight) {}

    [[nodiscard]] uint32_t frames_in_flight() const noexcept { return m_count; }
    [[nodiscard]] uint32_t slot() const noexcept { return m_slot; }
    /// Number of frames already submitted (0 before the first frame).
    [[nodiscard]] uint64_t frame_number() const noexcept { return m_frame; }

    /// Marks the current frame as submitted and moves to the next slot.
    uint32_t advance() noexcept {
        ++m_frame;
        m_slot = static_cast<uint32_t>(m_frame % m_count);
        return m_slot;
    }

private:
    uint32_t m_count;
    uint32_t m_slot  = 0;
    uint64_t m_frame = 0;
};

/// Deferred destruction of GPU resources, bucketed per frame slot.
///
/// A resource retired while slot S is recording may still be referenced by S's
/// in-flight submission, so it is destroyed only after S's fence was waited on
/// (the next time S is reused, or on wait_idle()).
class RetireQueue {
public:
    explicit RetireQueue(uint32_t slots = 2)
        : m_buckets(slots == 0 ? 1u : slots) {}

    void retire(uint32_t slot, std::function<void()> deleter) {
        if (!deleter) return;
        m_buckets[slot % m_buckets.size()].push_back(std::move(deleter));
    }

    /// Runs and clears every deleter bucketed for `slot`.
    /// Call only after that slot's fence has been waited on.
    void flush(uint32_t slot) {
        auto& bucket = m_buckets[slot % m_buckets.size()];
        auto pending = std::move(bucket);
        bucket.clear();
        for (auto& deleter : pending) {
            if (deleter) deleter();
        }
    }

    /// Runs and clears every pending deleter. Requires an idle device.
    void flush_all() {
        for (std::size_t i = 0; i < m_buckets.size(); ++i) {
            flush(static_cast<uint32_t>(i));
        }
    }

    [[nodiscard]] std::size_t pending() const noexcept {
        std::size_t total = 0;
        for (const auto& bucket : m_buckets) total += bucket.size();
        return total;
    }

    [[nodiscard]] std::size_t pending(uint32_t slot) const noexcept {
        return m_buckets[slot % m_buckets.size()].size();
    }

    [[nodiscard]] std::size_t slots() const noexcept { return m_buckets.size(); }

private:
    std::vector<std::vector<std::function<void()>>> m_buckets;
};

} // namespace ski::render
