#pragma once

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <vector>

namespace pulse::audio {

/// Lock-free single-producer / single-consumer ring buffer of floats.
///
/// One thread may call the producer functions (`writeAvailable`, `write`) and one other thread the
/// consumer functions (`readAvailable`, `read`, `discardAll`). Neither side allocates or blocks, so
/// both are safe in a real-time audio callback. The capacity is rounded up to a power of two.
class RingBuffer {
public:
    explicit RingBuffer(std::size_t minCapacity)
        : m_data(std::bit_ceil(minCapacity < 2 ? std::size_t{2} : minCapacity)),
          m_mask(m_data.size() - 1) {}

    [[nodiscard]] std::size_t capacity() const { return m_data.size(); }

    // --- Producer side ------------------------------------------------------------------------

    [[nodiscard]] std::size_t writeAvailable() const {
        const auto write = m_write.load(std::memory_order_relaxed);
        const auto read = m_read.load(std::memory_order_acquire);
        return capacity() - (write - read);
    }

    /// Writes up to @p count floats; returns how many were written.
    std::size_t write(const float* src, std::size_t count) {
        const auto write = m_write.load(std::memory_order_relaxed);
        const auto read = m_read.load(std::memory_order_acquire);
        const std::size_t n = std::min(count, capacity() - (write - read));
        for (std::size_t i = 0; i < n; ++i) {
            m_data[(write + i) & m_mask] = src[i];
        }
        m_write.store(write + n, std::memory_order_release);
        return n;
    }

    /// Total number of floats ever written (never reset): where the next `write` will land.
    /// Producer side. Together with `readIndex` it gives positions that stay comparable for the
    /// whole life of the buffer, e.g. to mark where a new track starts.
    [[nodiscard]] std::size_t writeIndex() const { return m_write.load(std::memory_order_relaxed); }

    // --- Consumer side ------------------------------------------------------------------------

    /// Total number of floats ever read or discarded. Consumer side.
    [[nodiscard]] std::size_t readIndex() const { return m_read.load(std::memory_order_relaxed); }

    [[nodiscard]] std::size_t readAvailable() const {
        const auto write = m_write.load(std::memory_order_acquire);
        const auto read = m_read.load(std::memory_order_relaxed);
        return write - read;
    }

    /// Reads up to @p count floats; returns how many were read.
    std::size_t read(float* dst, std::size_t count) {
        const auto write = m_write.load(std::memory_order_acquire);
        const auto read = m_read.load(std::memory_order_relaxed);
        const std::size_t n = std::min(count, write - read);
        for (std::size_t i = 0; i < n; ++i) {
            dst[i] = m_data[(read + i) & m_mask];
        }
        m_read.store(read + n, std::memory_order_release);
        return n;
    }

    /// Drops everything written so far. Consumer side only: the producer must not be writing
    /// concurrently if the caller needs an exact "empty after this call" guarantee.
    void discardAll() {
        m_read.store(m_write.load(std::memory_order_acquire), std::memory_order_release);
    }

private:
    // Indices only ever grow (wrapping at 2^64); the slot is `index & mask`.
    alignas(64) std::atomic<std::size_t> m_write{0};
    alignas(64) std::atomic<std::size_t> m_read{0};
    std::vector<float> m_data;
    std::size_t m_mask;
};

} // namespace pulse::audio
