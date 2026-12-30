#pragma once

#include "gtr/core/SpscQueue.h"

#include <atomic>
#include <memory>
#include <mutex>

namespace gtr
{

/**
    Hands large objects, such as impulse responses or whole execution plans, to the audio thread without locks.

    Any other thread calls publish(), which swaps one atomic pointer. The audio thread collects the newest object with
    acquire() and gives the replaced one back with retire(). It never frees memory: that happens in collectGarbage().
    An object that is overwritten before the audio thread saw it is freed at once by the publisher.
*/
template <typename Object>
class RealtimeSlot
{
public:
    RealtimeSlot() = default;
    RealtimeSlot(const RealtimeSlot&) = delete;
    RealtimeSlot& operator=(const RealtimeSlot&) = delete;

    /** The audio thread must have stopped using this slot. */
    ~RealtimeSlot()
    {
        delete pending.load(std::memory_order_acquire);
        collectGarbage();
    }

    /** Any thread except the audio thread. */
    void publish(std::unique_ptr<Object> object)
    {
        delete pending.exchange(object.release(), std::memory_order_acq_rel);
        collectGarbage();
    }

    /** Any thread except the audio thread. */
    void collectGarbage()
    {
        const std::lock_guard lock(collectorMutex); // serializes the collectors, the audio thread never takes it
        Object* object = nullptr;
        while (retired.pop(object))
            delete object;
    }

    [[nodiscard]] bool hasPending() const noexcept { return pending.load(std::memory_order_acquire) != nullptr; }

    /** Audio thread: returns the newest object, or nullptr if there is none. The caller owns it until retire().
        Refuses while the way back is full, so that retire() cannot fail afterwards. */
    [[nodiscard]] Object* acquire() noexcept
    {
        if (!hasPending() || retired.isFull())
            return nullptr;
        return pending.exchange(nullptr, std::memory_order_acq_rel);
    }

    /** Audio thread: gives an object back that is no longer used. Accepts nullptr. */
    void retire(Object* object) noexcept
    {
        if (object != nullptr)
            retired.push(object);
    }

private:
    static_assert(std::atomic<Object*>::is_always_lock_free);

    std::atomic<Object*> pending{nullptr};
    SpscQueue<Object*, 16> retired;
    std::mutex collectorMutex;
};

} // namespace gtr
