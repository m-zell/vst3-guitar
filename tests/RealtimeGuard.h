#pragma once

/**
    Counts what is forbidden on the audio thread while it exists: every allocation and release of memory by the
    calling thread, on Linux also malloc() and mutexes.
*/
class RealtimeGuard
{
public:
    RealtimeGuard() noexcept;
    ~RealtimeGuard();
    [[nodiscard]] int violations() const noexcept;
};
