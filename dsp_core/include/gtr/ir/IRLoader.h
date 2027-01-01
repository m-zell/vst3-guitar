#pragma once

#include "gtr/core/RealtimeSlot.h"
#include "gtr/core/Status.h"
#include "gtr/ir/PartitionedConvolver.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace gtr
{

/**
    The gain that gives every impulse response the same energy, so that changing cabinets changes the tone more than the
    loudness. A higher sample rate spreads the same response over more and smaller samples. Their squares add up to
    less, so the rate belongs into the calculation. Otherwise a project at 96 kHz would be 3 dB louder.
*/
[[nodiscard]] double unitEnergyGain(double sumOfSquares, double sampleRate) noexcept;

/** The mailbox between the loader and one cabinet. Shared ownership lets the cabinet disappear while loading. */
class IrMailbox
{
public:
    enum class State
    {
        Empty,
        Loading,
        Ready,
        Failed
    };

    RealtimeSlot<PreparedIr> slot; ///< The audio thread only touches this member.

    [[nodiscard]] State state() const noexcept { return currentState.load(std::memory_order_acquire); }
    [[nodiscard]] std::string error() const;

private:
    friend class IRLoader;

    std::atomic<State> currentState{State::Empty};
    uint64_t newestRequest = 0; ///< Protected by the mutex, like the message.
    std::string message;
    mutable std::mutex mutex;
};

/**
    Loads impulse responses on a background thread.

    The worker reads the file, converts it to the sample rate of the engine, evens out its loudness, cuts it into
    partitions and transforms them. Only then it publishes the finished PreparedIr with one atomic pointer swap, so
    the audio thread never waits and never sees a half-finished impulse response. If several files are requested for
    the same mailbox, only the last one arrives.
*/
class IRLoader
{
public:
    /** Longer files are faded out at this length. Guitar cabinets have decayed long before. */
    static constexpr double kMaxSeconds = 0.2;

    IRLoader();
    ~IRLoader(); ///< Waits for the file that is being loaded and drops the rest.
    IRLoader(const IRLoader&) = delete;
    IRLoader& operator=(const IRLoader&) = delete;

    /** Returns immediately. The result arrives in the mailbox. Call it from any thread except the audio thread. */
    void loadAsync(const std::shared_ptr<IrMailbox>& mailbox, std::string path, double sampleRate);

    /** Loads on the calling thread, for use while no audio is processed, such as in prepare(). */
    static Status loadNow(IrMailbox& mailbox, const std::string& path, double sampleRate);

    /** For tests and offline rendering. */
    void waitUntilIdle();

    /** The preparation on its own: sample rate conversion, length limit, fade-out and normalization. */
    static std::vector<float> condition(const std::vector<float>& samples, double sourceRate, double targetRate);

private:
    struct Job
    {
        std::shared_ptr<IrMailbox> mailbox;
        std::string path;
        double sampleRate;
        uint64_t request;
    };

    static uint64_t begin(IrMailbox& mailbox);
    static Status run(IrMailbox& mailbox, const std::string& path, double sampleRate, uint64_t request);
    void work();

    std::mutex mutex;
    std::condition_variable wake, idle;
    std::deque<Job> jobs;
    bool busy = false, stopping = false;
    std::thread worker;
};

} // namespace gtr
