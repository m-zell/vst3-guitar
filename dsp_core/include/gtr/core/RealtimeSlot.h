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

    /** Hands over a new object. It replaces one that the audio thread has not collected yet.
        @param object Belongs to the slot from now on.
        @par Thread
        Any except the audio thread. */
    void publish(std::unique_ptr<Object> object)
    {
        delete pending.exchange(object.release(), std::memory_order_acq_rel);
        collectGarbage();
    }

    /** Deletes the objects that the audio thread has given back. Call it regularly, for example in
        IAudioModule::housekeeping().
        @par Thread
        Any except the audio thread. */
    void collectGarbage()
    {
        const std::lock_guard lock(collectorMutex); // serializes the collectors, the audio thread never takes it
        Object* object = nullptr;
        while (retired.pop(object))
            delete object;
    }

    /** Whether an object waits for acquire().
        @return True from publish() to acquire().
        @par Thread
        Any. */
    [[nodiscard]] bool hasPending() const noexcept { return pending.load(std::memory_order_acquire) != nullptr; }

    /** Collects the newest object. Refuses while the way back is full, so that retire() cannot fail afterwards.
        @return nullptr if there is none. Otherwise the caller owns it until retire().
        @par Thread
        Audio thread. */
    [[nodiscard]] Object* acquire() noexcept
    {
        if (!hasPending() || retired.isFull())
            return nullptr;
        return pending.exchange(nullptr, std::memory_order_acq_rel);
    }

    /** Gives an object back that is no longer used.
        @param object From acquire(), or nullptr, which does nothing.
        @par Thread
        Audio thread. */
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
