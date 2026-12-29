#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

namespace sdc
{
/** Bounded lock-free single-producer/single-consumer queue. No allocation, no locks: safe on the audio thread. */
template <typename T, std::size_t Capacity>
class SpscQueue
{
    static_assert ((Capacity & (Capacity - 1)) == 0, "capacity must be a power of two");
    static_assert (std::is_trivially_copyable_v<T>);

public:
    bool push (const T& item) noexcept
    {
        const auto h = head.load (std::memory_order_relaxed);
        if (h - tail.load (std::memory_order_acquire) >= Capacity)
            return false;
        buffer[h & (Capacity - 1)] = item;
        head.store (h + 1, std::memory_order_release);
        return true;
    }

    bool pop (T& out) noexcept
    {
        const auto t = tail.load (std::memory_order_relaxed);
        if (t == head.load (std::memory_order_acquire))
            return false;
        out = buffer[t & (Capacity - 1)];
        tail.store (t + 1, std::memory_order_release);
        return true;
    }

private:
    std::array<T, Capacity> buffer{};
    alignas (64) std::atomic<std::size_t> head{ 0 };
    alignas (64) std::atomic<std::size_t> tail{ 0 };
};
} // namespace sdc
