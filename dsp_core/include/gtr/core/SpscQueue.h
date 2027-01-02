#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

namespace gtr
{

/** Wait-free queue for exactly one producing and one consuming thread.
    @tparam Value Copied byte by byte, so it must be trivially copyable.
    @tparam Capacity Largest number of waiting values. Must be a power of two. */
template <typename Value, size_t Capacity>
class SpscQueue
{
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0);
    static_assert(std::is_trivially_copyable_v<Value>);

public:
    /** Adds a value at the end.
        @param value Is copied.
        @return False if the queue is full.
        @par Thread
        Producer. */
    bool push(const Value& value) noexcept
    {
        const auto write = writeIndex.load(std::memory_order_relaxed);
        if (write - readIndex.load(std::memory_order_acquire) == Capacity)
            return false;
        items[write & (Capacity - 1)] = value;
        writeIndex.store(write + 1, std::memory_order_release);
        return true;
    }

    /** Takes the oldest value.
        @param value Receives it. Stays as it was if the queue is empty.
        @return False if the queue is empty.
        @par Thread
        Consumer. */
    bool pop(Value& value) noexcept
    {
        const auto read = readIndex.load(std::memory_order_relaxed);
        if (read == writeIndex.load(std::memory_order_acquire))
            return false;
        value = items[read & (Capacity - 1)];
        readIndex.store(read + 1, std::memory_order_release);
        return true;
    }

    /** Whether push() would fail. Only the producer may rely on this: the free space can grow at any time but not shrink.
        @return True if there is no space left. */
    [[nodiscard]] bool isFull() const noexcept
    {
        return writeIndex.load(std::memory_order_relaxed) - readIndex.load(std::memory_order_acquire) == Capacity;
    }

private:
    std::array<Value, Capacity> items{};
    alignas(64) std::atomic<size_t> writeIndex{0};
    alignas(64) std::atomic<size_t> readIndex{0};
};

} // namespace gtr
