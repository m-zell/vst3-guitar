#pragma once

#include <algorithm>
#include <cmath>

namespace gtr
{

/** Moves in a straight line to its target, so that gains do not click. */
class LinearRamp
{
public:
    void prepare(double sampleRate, double seconds) noexcept
    {
        length = std::max(1, int(sampleRate * seconds));
        restart();
    }

    /** The next target applies at once, because there is no sound yet that could click. */
    void restart() noexcept { fresh = true; }

    void setTarget(float value) noexcept
    {
        if (fresh)
        {
            current = target = value;
            remaining = 0;
            fresh = false;
            return;
        }
        if (value == target)
            return;
        target = value;
        remaining = length;
        step = (target - current) / float(length);
    }

    float next() noexcept
    {
        if (remaining == 0)
            return target;
        current = --remaining == 0 ? target : current + step;
        return current;
    }

    [[nodiscard]] bool isMoving() const noexcept { return remaining > 0; }
    [[nodiscard]] float value() const noexcept { return remaining == 0 ? target : current; }

private:
    float current = 0.0f, target = 0.0f, step = 0.0f;
    int length = 1, remaining = 0;
    bool fresh = true;
};

/** Smooths a control value once per block. Filters are redesigned from it, which would be wasteful per sample. */
class BlockSmoother
{
public:
    /** Returns true if the value moved, which means that everything derived from it is outdated. */
    bool advance(float target, float amount = 0.2f) noexcept
    {
        if (!valid)
        {
            current = target;
            valid = true;
            return true;
        }
        if (current == target)
            return false;
        const auto distance = target - current;
        current = std::abs(distance) <= 1e-3f * (std::abs(target) + 1e-2f) ? target : current + amount * distance;
        return true;
    }

    /** The next call of advance() jumps to its target and reports a change. */
    void invalidate() noexcept { valid = false; }
    [[nodiscard]] float value() const noexcept { return current; }

private:
    float current = 0.0f;
    bool valid = false;
};

} // namespace gtr
