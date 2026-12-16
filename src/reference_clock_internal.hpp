#pragma once

#include <chrono>
#include <hardware/timer.h>

// Based on the pico-sdk implementation of the internal oscillator
struct InternalOscClock
{
    // no `rep`!
    // This, and the signed difference probably makes it unusable for standard library calls.
    // Change it to signed only if that matters.

    using period = std::micro;
    // normal duration: Signed, to take meaningful differences
    using duration = std::chrono::duration<int32_t, period>;
    // Absolute timepoint: unsigned.
    using duration_unsigned = std::chrono::duration<uint32_t, period>;
    using time_point = std::chrono::time_point<InternalOscClock, duration_unsigned>;

    static constexpr bool is_steady = true;

    static
    time_point
    now() noexcept
    {
        // comment this in to test early wraparound.
        // return time_point{duration{time_us_32() + (std::numeric_limits<time_point::rep>::max() - 20'000'000)}};
        return time_point{duration{time_us_32()}};
    }
};