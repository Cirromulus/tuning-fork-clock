#pragma once

#include <chrono>
#include <hardware/timer.h>

// Based on the pico-sdk implementation of the internal oscillator
struct InternalOscClock
{
    using duration = std::chrono::microseconds;
    using rep = uint32_t;
    using period = duration::period;
    using time_point = std::chrono::time_point<InternalOscClock, duration>;

    static constexpr bool is_steady = true;

    static
    time_point
    now() noexcept
    {
        return time_point{duration{time_us_32()}};
    }
};