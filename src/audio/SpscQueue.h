#pragma once

#include <array>
#include <atomic>
#include <cstddef>

namespace pulse::audio {

/// Lock-free single-producer / single-consumer queue with a fixed capacity.
///
/// The producer thread calls `hasSpace` / `push`; the consumer thread calls `front` / `pop` /
/// `clear`. Neither side allocates or blocks, so the consumer may be a real-time audio callback.
/// @p T must be trivially copyable.
template <typename T, std::size_t Capacity> class SpscQueue {
    static_assert(Capacity >= 2, "a queue needs room for at least two items");

public:
    // --- Producer side ------------------------------------------------------------------------

    [[nodiscard]] bool hasSpace() const {
        return m_write.load(std::memory_order_relaxed) - m_read.load(std::memory_order_acquire) <
               Capacity;
    }

    /// Returns false (and stores nothing) when the queue is full.
    bool push(const T& item) {
        const auto write = m_write.load(std::memory_order_relaxed);
        if (write - m_read.load(std::memory_order_acquire) >= Capacity) {
            return false;
        }
        m_items[write % Capacity] = item;
        m_write.store(write + 1, std::memory_order_release);
        return true;
    }

    // --- Consumer side ------------------------------------------------------------------------

    /// The oldest item, or null when empty. Valid until the next `pop` / `clear`.
    [[nodiscard]] const T* front() const {
        const auto read = m_read.load(std::memory_order_relaxed);
        if (m_write.load(std::memory_order_acquire) == read) {
            return nullptr;
        }
        return &m_items[read % Capacity];
    }

    void pop() {
        const auto read = m_read.load(std::memory_order_relaxed);
        if (m_write.load(std::memory_order_acquire) != read) {
            m_read.store(read + 1, std::memory_order_release);
        }
    }

    /// Drops everything queued so far. The producer must not be pushing at that moment if the
    /// caller needs an exact "empty after this call" guarantee.
    void clear() {
        m_read.store(m_write.load(std::memory_order_acquire), std::memory_order_release);
    }

private:
    alignas(64) std::atomic<std::size_t> m_write{0};
    alignas(64) std::atomic<std::size_t> m_read{0};
    std::array<T, Capacity> m_items{};
};

} // namespace pulse::audio
