#include <cstddef>
#include <hardware/timer.h>
#include <pico/multicore.h>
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
#include "fork_measurement.hpp"
#include "clock_internal.hpp"
#include "clock_external.hpp"

#include "lib/pll/pll.hpp"
#include "tests.hpp"

#include <pico/stdlib.h>


// #include <pico/multicore.h>

#include <stdio.h>
#include <cinttypes>   // uhg, oldschool
#include <array>

using namespace std::literals;
using namespace forg; // fuggg
using namespace clocksource;


using TheFork = Fork<
    Parameters
    {
        .sensePin = config::forkWatchPin,
        .drivePin = config::forkWatchPin,
        .pllParams = pll::Parameters
        {
            .centerFrequencyHz =config::expectedOscFreq,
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


// ----------------
// C function pointer for object oriented function call wrapper
static TheFork* globalForkForC = nullptr;
static void forkFeedbackFunction()
{
    if (globalForkForC != nullptr)
    {
        globalForkForC->driveFeedback();
    }
}
// ----------------
                                                     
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
    
    TheFork forkFeedback{};
    globalForkForC = &forkFeedback;
    multicore_launch_core1(forkFeedbackFunction);

    Estimator timeEstimator{
        PolynomCalc{config::temperatureCalibrationPolynom},
        PolynomCalc{config::tempRateCalibrationPolynom},
        Damper{config::dampFactor}
    };

    // Blocks for as long as the sensor is not ready.
    environment.initBlocking();

    // -- init done --
    display.showInfo("InitDone");

    static constexpr size_t printHeaderEveryNLines = 60 * (config::periodsPerMeasurement / config::expectedOscFreq);


    // main bigloop: get samples, estimate, print.
    while(true)
    {
        // This could have some serious Nebenläufigkeit problems.
        const auto forkMeasurement = forkFeedback.getSignal();

        if (not forkFeedback.isLocked())
        {
            display.showError("No Lock");
            status.noSignal();
        }
        
        // Handling sanity of measured values
        // This is based on internal reference, because precision is not important
        if (forkMeasurement.frequencyHz > (config::expectedOscFreq + config::expectedDeviation))
        {
            display.showError("fTooLow");
            status.tooLowFrequency();
            printf("Fork frequency too low: %luHz\n", forkMeasurement.frequencyHz);
            continue;
        }
        else if (forkMeasurement.frequencyHz < (config::expectedOscFreq - config::expectedDeviation))
        {
            display.showError("fTooHigh");
            status.tooHighFrequency();
            printf("Fork frequency too high: %luHz\n", forkMeasurement.frequencyHz);
            continue;
        }
        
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
            logger.addDataPoint(forkMeasurement.numCycles,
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
