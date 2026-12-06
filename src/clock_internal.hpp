#pragma once

#include <chrono>
#include <hardware/timer.h>

// Based on the pico-sdk implementation of the internal oscillator
struct InternalOscClock
{

    using duration = std::chrono::microseconds;
    using rep = duration::rep;
    using period = duration::period;
    using time_point = std::chrono::time_point<InternalOscClock, duration>;

    static constexpr bool is_steady = true;

    constexpr
    time_point
    now() const noexcept
    {
        return timer_time_us_32();
    }

};