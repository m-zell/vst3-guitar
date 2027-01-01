#include "gtr/ir/IRLoader.h"

#include "gtr/dsp/Math.h"
#include "gtr/ir/WavFile.h"

#include <cmath>
#include <exception>

namespace gtr
{

namespace
{

/** Band-limited interpolation with a windowed sinc. Slow but exact, which is right for a background thread. */
std::vector<float> resample(const std::vector<float>& input, double sourceRate, double targetRate)
{
    if (std::abs(sourceRate - targetRate) < 1e-6)
        return input;
    const auto ratio = targetRate / sourceRate;
    const auto cutoff = std::min(1.0, ratio) * 0.97;
    const auto halfWidth = 32.0 / cutoff;
    std::vector<float> output(size_t(std::ceil(double(input.size()) * ratio)));
    for (size_t i = 0; i < output.size(); ++i)
    {
        const auto center = double(i) / ratio;
        const auto first = std::max(0L, long(std::ceil(center - halfWidth)));
        const auto last = std::min(long(input.size()) - 1, long(std::floor(center + halfWidth)));
        double sum = 0;
        for (auto n = first; n <= last; ++n)
        {
            const auto distance = double(n) - center;
            const auto x = kPi * cutoff * distance;
            const auto sinc = std::abs(x) < 1e-9 ? 1.0 : std::sin(x) / x;
            const auto window = 0.5 + 0.5 * std::cos(kPi * distance / halfWidth);
            sum += input[size_t(n)] * sinc * window;
        }
        output[i] = float(sum * cutoff);
    }
    return output;
}

} // namespace

double unitEnergyGain(double sumOfSquares, double sampleRate) noexcept
{
    return std::sqrt(48000.0 / (sumOfSquares * sampleRate));
}

std::string IrMailbox::error() const
{
    const std::lock_guard lock(mutex);
    return message;
}

IRLoader::IRLoader() : worker([this] { work(); }) {}

IRLoader::~IRLoader()
{
    {
        const std::lock_guard lock(mutex);
        stopping = true;
        jobs.clear();
    }
    wake.notify_all();
    worker.join();
}

uint64_t IRLoader::begin(IrMailbox& mailbox)
{
    const std::lock_guard lock(mailbox.mutex);
    mailbox.currentState.store(IrMailbox::State::Loading, std::memory_order_release);
    mailbox.message.clear();
    return ++mailbox.newestRequest;
}

void IRLoader::loadAsync(const std::shared_ptr<IrMailbox>& mailbox, std::string path, double sampleRate)
{
    const auto request = begin(*mailbox);
    {
        const std::lock_guard lock(mutex);
        jobs.push_back({mailbox, std::move(path), sampleRate, request});
    }
    wake.notify_one();
}

Status IRLoader::loadNow(IrMailbox& mailbox, const std::string& path, double sampleRate)
{
    return run(mailbox, path, sampleRate, begin(mailbox));
}

Status IRLoader::run(IrMailbox& mailbox, const std::string& path, double sampleRate, uint64_t request)
{
    std::unique_ptr<PreparedIr> prepared;
    auto status = Status::success();
    try
    {
        WavData wav;
        status = readWavFile(path, wav);
        if (status)
        {
            // Cabinets are mono. Mixing the channels of a stereo file would cancel frequencies, so take the left one
            const auto samples = condition(wav.channels[0], wav.sampleRate, sampleRate);
            if (samples.empty())
                status = Status::failure("\"" + path + "\" is silent");
            else
                prepared = std::make_unique<PreparedIr>(samples);
        }
    }
    catch (const std::exception& exception)
    {
        status = Status::failure("Cannot load \"" + path + "\": " + exception.what());
    }

    const std::lock_guard lock(mailbox.mutex);
    if (mailbox.newestRequest != request)
        return status; // a newer file is on its way
    mailbox.message = status.error;
    if (status)
        mailbox.slot.publish(std::move(prepared));
    mailbox.currentState.store(status ? IrMailbox::State::Ready : IrMailbox::State::Failed, std::memory_order_release);
    return status;
}

std::vector<float> IRLoader::condition(const std::vector<float>& samples, double sourceRate, double targetRate)
{
    // Resampling only what is needed, plus some room for the filter
    const auto needed = std::min(samples.size(), size_t((kMaxSeconds + 0.01) * sourceRate));
    auto result = resample({samples.begin(), samples.begin() + std::ptrdiff_t(needed)}, sourceRate, targetRate);

    const auto limit = size_t(kMaxSeconds * targetRate);
    if (result.size() > limit)
    {
        result.resize(limit);
        const auto fade = limit / 8;
        for (size_t i = 0; i < fade; ++i)
            result[limit - 1 - i] *= float(0.5 - 0.5 * std::cos(kPi * double(i) / double(fade)));
    }

    // The same energy for every file: switching between cabinets then changes the tone more than the loudness
    double energy = 0;
    for (const auto sample : result)
        energy += double(sample) * sample;
    if (energy < 1e-12)
        return {};
    const auto gain = float(unitEnergyGain(energy, targetRate));
    for (auto& sample : result)
        sample *= gain;
    return result;
}

void IRLoader::waitUntilIdle()
{
    std::unique_lock lock(mutex);
    idle.wait(lock, [this] { return jobs.empty() && !busy; });
}

void IRLoader::work()
{
    std::unique_lock lock(mutex);
    while (true)
    {
        wake.wait(lock, [this] { return stopping || !jobs.empty(); });
        if (stopping)
            return;
        auto job = std::move(jobs.front());
        jobs.pop_front();
        busy = true;
        lock.unlock();
        (void)run(*job.mailbox, job.path, job.sampleRate, job.request); // the mailbox keeps the error
        job = {};
        lock.lock();
        busy = false;
        if (jobs.empty())
            idle.notify_all();
    }
}

} // namespace gtr
