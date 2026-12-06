#pragma once

#include <lib/pll/pll.hpp>

// Will be removed
#include "include/config.hpp"

#include <hardware/gpio.h>
#include <pico/util/queue.h>

#include <optional>

struct Parameters
{
    // TODO: Make sure this is an ADC port
    unsigned sensePin;
    // This may be a normal binary GPIO
    unsigned drivePin;

    double expectedFrequencyHz;

    double maxExpectedDeviationHz;
};

// This will be removed later
struct Measurement
{
    OscCount internalReference;
    std::optional<OscCount> externalReference;
};

// TODO: WHYY!!
template <typename T>
constexpr
T
local_abs(T const& val)
{
    if (val > 0) return val; else return -val;
}

// TODO: Move somewhere else!!
using ExternalReferenceClock = clocksource::External<config::referenceClockPin,
                                                     config::referenceClockFrequency>;
// Especially that.
ExternalReferenceClock* externalReferenceClock = nullptr;


template<Parameters params>
class Fork
{

public:
    // This will be removed. Ugly!!
    static void
    setup()
    {
        queue_init(&period_fifo, sizeof(Measurement), config::fifoSize);
        setup_gpio(true);
    }


    static void
    jump_start(uint16_t duration_ms)
    {
        setup_gpio(false);

        constexpr uint32_t period_us = (1 / params.expectedFrequencyHz) / 1'000'000;
        // this division is not precise, so we probably will be slightly out of tune!
        constexpr uint32_t halfPeriod_us = period_us / 2;
        constexpr int32_t err = period_us - (halfPeriod_us * 2);
        constexpr int32_t maxErr = (1 / params.maxExpectedDeviationHz) / 1'000'000 / 2;
        static_assert(local_abs(err) <= maxErr, "Too much out of tune!");
        

        const OscCount periodsToStimulate = (duration_ms * 1000) / period_us;

        // instead of rounding up, loop always one more time than requested (hehe)
        for (OscCount i = 0; i <= periodsToStimulate; i++)
        {
            gpio_put(config::forkWatchPin, false);
            sleep_us(period_us / 2);
            gpio_put(config::forkWatchPin, true);
            sleep_us(period_us / 2);
        }
        gpio_put(config::forkWatchPin, false);

        // todo: Setup whatever it was before instead!
        setup_gpio(true);
    }

    std::optional<Measurement>
    static getNewMeasurement()
    {
        Measurement forkMeasurement;
        if (queue_try_remove(&Fork::period_fifo, &forkMeasurement))
        {
            return forkMeasurement;
        }
        return std::nullopt;
    }

private:

    static void
    setup_gpio(bool enable = true)
    {
        if (enable)
        {
            gpio_set_dir(params.sensePin, GPIO_IN);
            gpio_put(params.sensePin, 0);  // probably
            gpio_set_pulls(params.sensePin, false, true);    // "Weak" pulldown
        }
        else
        {
            gpio_set_dir(params.sensePin, GPIO_OUT);
            gpio_put(params.sensePin, 0);
        }
        gpio_set_function(params.sensePin, GPIO_FUNC_SIO);
        // enable or disable the callback
        gpio_set_irq_enabled_with_callback(params.sensePin,
                                        GPIO_IRQ_EDGE_RISE,
                                        enable,
                                        &fork_osc_callback);
    }

    // the fork cycle counter
    static void
    fork_osc_callback(uint gpio, uint32_t events)
    {
        // we just assume that this callback is only used for the correct gpio
        // if (gpio != config::forkWatchPin) {...}

        // Hot cycle:
        // The more repeatable this counts, the better phase variance gets
        static size_t currentCycle = 0;
        static AbsTime cycleStartTime_internal = clocksource::Internal::getCurrentReferenceTicks();
        static std::optional<AbsTime> cycleStartTime_external = externalReferenceClock->getCurrentReferenceTicks();

        if (currentCycle >= config::periodsPerMeasurement)
        {
            const AbsTime now_internal = clocksource::Internal::getCurrentReferenceTicks();
            const std::optional<AbsTime> now_external = externalReferenceClock->getCurrentReferenceTicks();

            Measurement newMeasurement{};
            newMeasurement.internalReference = now_internal - cycleStartTime_internal;
            // I don't know whether this is actually readable or not... if both have value, then do difference.
            newMeasurement.externalReference = now_external.and_then(
                    [](const AbsTime& now){
                        return cycleStartTime_external.transform(
                            [&now](const AbsTime& startTime){ return static_cast<DiffTime>(now - startTime);}
                        );
                    });
            if (!queue_try_add(&Fork::period_fifo, &newMeasurement))
            {
                // this happens if we can't consume the counts
                // in the main estimate & display loop
                // Should not happen. Especially not regularly.
                printf("FIFO was full\n");
            };

            cycleStartTime_internal = now_internal;
            cycleStartTime_external = now_external;
            currentCycle = 0;
        }
        else
        {
            currentCycle++;
        }
    }

    // ugh, globals
    static queue_t period_fifo;
};

template<Parameters params>
inline queue_t Fork<params>::period_fifo;