#include <include/config.hpp>
#include <lib/led.hpp>
#include <mcp23017.h>

#include "estimator.hpp"
#include "environment.hpp"
#include "ddf.hpp"
#include "display.hpp"
#include "csvlogger.hpp"
#include "absolute_time.hpp"
#include "command.hpp"
#include "fork_feedback.hpp"
#include "clock_internal.hpp"
#include "clock_external.hpp"
#include "soft_schedule.hpp"

#include "tests.hpp"

#include <pico/stdlib.h>
#include <pico/multicore.h>

#include <cstddef>
#include <stdio.h>
#include <cinttypes>
#include <array>

using namespace std::literals;
using namespace forg; // fuggg
using namespace clocksource;


using TheFork = ForkFeedback<
    InternalOscClock,
    Parameters
    {
        .sensePin = config::forkWatchPin,
        .drivePin = config::forkWatchPin,
        .pllParams = pll::Parameters
        {
            .centerFrequencyHz =config::expectedForkFreq,
            .loopBandwidthHz = 1.0,
            .loopBandwidthIfLockedHz = .25,
            .gain = 0.2,
            .gainIfLocked = 0.15,
            .maxFrequencyDeviationHz = config::expectedDeviation,

            .phaseDetectorCutoffHz = 5,
            .phaseDetectorCutoffIfLockedHz = 2,
            .lockFilterCutoffHz = .5,
            .lockedAtValue = 0.1,

            .cutoffFrequencyHighpassHz = 120,
            .maxGainNormalizer = 16,
            .rmsFilterCutoffHz = .5,
            .gainFilterCutoffHz = .25,
        },
        .threshold = .1,
        .phaseOffset = 0
    }
>;

// TODO: Add thread that
// watches serial input for set-time commands.
// Might also do the display sometime, perhaps.

using ExternalReferenceClock = clocksource::External<config::referenceClockPin,
                                                     config::referenceClockFrequency>;



// TODO: Move?
template <typename Fork, typename ClockSource>
class ForkMeasurement
{
    // Uff! Es kann nur einen geben!
    static Fork* globalForkForC;

    // C function pointer for object oriented function call wrapper
    static void
    forkFeedbackFunction()
    {
        // FIXME: Do we want to have these checks in place?
        // Should only happen on boot
        if (globalForkForC != nullptr)
        {
            globalForkForC->driveFeedback();
        }
    }

public:
    struct Measurement
    {
        uint32_t fork_counts_delta;
        typename ClockSource::duration internalDeltaT;
        bool isLocked;

        // obviously only precise against internal clock
        constexpr
        double
        getFrequency_Hz() const
        {
            const auto deltaT_s = std::chrono::duration<double>(internalDeltaT).count();
            return fork_counts_delta / deltaT_s;
        }
    };

    ForkMeasurement(ClockSource const& clock,
                    typename ClockSource::duration const& updateEvery) :
        mForkFeedback(clock),
        mUpdateSchedule(clock, updateEvery)
    {
        globalForkForC = &mForkFeedback;
    }

    void
    startFeedback()
    {
        multicore_launch_core1(forkFeedbackFunction);
    }

    std::optional<Measurement>
    maybeGetNextPeriod()
    {
        if (not mUpdateSchedule.shouldTrigger())
        {
            return {};
        }
        const auto signal = mForkFeedback.getSignal();
        const auto timeSinceLastMeasurement = mUpdateSchedule.timeSinceTrigger();
        mUpdateSchedule.scheduleNext();

        const uint32_t cyclesSinceLastMeasurement = signal.numCycles - mLastForkCycles;
        mLastForkCycles = signal.numCycles;

        return Measurement{
            .fork_counts_delta = cyclesSinceLastMeasurement,
            .internalDeltaT = timeSinceLastMeasurement,
            .isLocked = mForkFeedback.isLocked()
        };
    }

private:
    uint32_t mLastForkCycles{0};

    Fork mForkFeedback;
    SoftSchedule<ClockSource> mUpdateSchedule{};
};

template <typename Fork, typename ClockSource>
Fork* ForkMeasurement<Fork, ClockSource>::globalForkForC = nullptr;
                                                     
int
main()
{
    setup_default_uart();
    stdio_init_all();

    WS2812LED led{onboardLedNr};
    Status status{led, 0x03};
    status.noSignal();  // default led color

    // only used for display.
    Mcp23017 expander{setupMcpI2c(), displayPortexpanderAddr};
    // mcpTest(expander);
    // minimalHDSPTest(expander);
    ClockDisplay display{expander, displayPinSetup};
    display.showInfo("Startup", {.fade_in = true, .fade_out = true});

    InternalOscClock internalClockSource{};

    ExternalReferenceClock externalClockSource{config::referenceClockDiffPin};   // init only now. It uses PIO.
    // This will block forever
    // externalSourceTest(externalClockSource, display);

    enviroment::SampleManager environment{internalClockSource, status, display, 1min};
    // this will block forever
    // bmeTest(bme);

    uart_inst_t* const commandPort = setupCommandPort();
    // uartTest(commandPort);
    uart_inst_t* const loggingPort = setupLogPort();
    // uartTest(loggingPort);

    CSVLogger logger{loggingPort};   // with default config
    AbsoluteTimeManager time{};
    CommandParser commandParser{time, display};
    
    ForkMeasurement<TheFork, InternalOscClock> forkMeasurement{internalClockSource, config::updateEstimationEvery};

    Estimator timeEstimator{
        PolynomCalc{config::temperatureCalibrationPolynom},
        PolynomCalc{config::tempRateCalibrationPolynom},
        Damper{config::dampFactor}
    };

    // ----- init

    forkMeasurement.startFeedback();

    // Blocks for as long as the sensor is not ready.
    environment.initBlocking();

    // -- init done --
    display.showInfo("InitDone");


    // main bigloop: get samples, estimate, print.
    while(true)
    {
        const auto maybeNewForkMeasurement = forkMeasurement.maybeGetNextPeriod();
        if (not maybeNewForkMeasurement)
        {
            // --------------------------------------------------------------
            // we have time to spare!
            // now and here would be time to do something
            if (uart_is_readable(commandPort))
            {
                // FIXME: Find out why spurious MSBit is set on every fourth char.
                // Perhaps unintentional FIFO flag?
                const uint8_t c = uart_getc(commandPort) & 0x7F;
                const auto maybeFeedback = commandParser.consumeCharacter(c);
                if (maybeFeedback)
                {
                    uart_puts(commandPort, *maybeFeedback);
                }
            }
            // --------------------------------------------------------------

            continue;
        }
        const auto& newForkMeasurement = *maybeNewForkMeasurement;

        if (not newForkMeasurement.isLocked)
        {
            display.showError("No Lock");
            status.noSignal();
        }
        
        // Handling sanity of measured values
        // This is based on internal reference, because precision is not important
        if (newForkMeasurement.getFrequency_Hz() > (config::expectedForkFreq + config::expectedDeviation))
        {
            display.showError("fTooLow");
            status.tooLowFrequency();
            printf("Fork frequency too low: %luHz\n", newForkMeasurement.getFrequency_Hz());
            continue;
        }
        else if (newForkMeasurement.getFrequency_Hz() < (config::expectedForkFreq - config::expectedDeviation))
        {
            display.showError("fTooHigh");
            status.tooHighFrequency();
            printf("Fork frequency too high: %luHz\n", newForkMeasurement.getFrequency_Hz());
            continue;
        }

        // ----
        
        const auto maybeExternalReference = externalClockSource.getTimeSinceReferenceStable_us();
        // Set status "default", will be overwritten later if something errored
        status.expectedFrequency(maybeExternalReference.has_value());

        const auto& maybeEnvMeasurement = environment.maybeUpdate();
        if (maybeEnvMeasurement.has_value())
        {
            const BME280::EnvironmentMeasurement& envMeasurement = *maybeEnvMeasurement;
            // we effectively skipped all unexpected samples.
            // Now: Estimate! and print.

            // ------ The Interesting Thing ------
            // FIXME: Previously the fact that we have something meant we advanced "numSamples" into the future.
            // Now we should either limit by checking forkMeasurement, or add the actual numCycles to this measurement function call!
            const double delta = timeEstimator.consumeNextMeasurement(envMeasurement.temperature_centidegree);
            time.increaseDelta_us(delta);
            const DiffTime currentDriftSinceBoot_us =
                externalClockSource.getTimeSinceReferenceStable_us()
                        .value_or(time_us_64())
                        - time.getElapsedTimeSinceBoot_us();
            // -----------------------------------


            // --- print current time to screen ---
            display.setElapsedTimeSinceBoot_us(time.getElapsedTimeSinceBoot_us());
            if (const auto maybeAbsoluteTime_us = time.getAbsoluteTime_us())
            {
                display.setAbsoluteTime_us(*maybeAbsoluteTime_us);
                if (const auto maybeDriftSinceUpdate_us = time.getDriftWhenAbsoluteTimeWasSet_us())
                {
                    // if we have it, show drift since set of time.
                    // FIXME: This decision probably should be done in the display itself.
                    display.setCurrentDrift_us(currentDriftSinceBoot_us - *maybeDriftSinceUpdate_us);
                }
            }
            else
            {
                // No absolute time, show drift since boot
                display.setCurrentDrift_us(currentDriftSinceBoot_us);
            }


            display.update();
            // ------------------------------------

            // ----- emit measurements to log -----
            // TODO: Update logger to contain the new interesting values
            logger.addDataPoint(newForkMeasurement.fork_counts_delta,
                                // Hmm, somehow pass more globally / explicitly the native resolution of this counter.
                                std::chrono::duration<uint32_t, std::micro>(newForkMeasurement.internalDeltaT).count(),
                                maybeExternalReference,
                                delta,
                                time.getElapsedTimeSinceBoot_us(),
                                timeEstimator.getEstimatedForkTemperature(),
                                currentDriftSinceBoot_us,
                                envMeasurement);
            // ------------------------------------
        }

    }

    return 0;
}
