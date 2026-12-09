#include <hardware/timer.h>
#include <include/config.hpp>
#include <lib/bme280.hpp>
#include <lib/led.hpp>
#include <mcp23017.h>

#include "estimator.hpp"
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

// TODO: Environment sample class

// will be set to true by environment sample timer
static volatile bool shouldSampleEnvironment = false;
repeating_timer_t environment_sample_timer;

// Timer for enviroment sampling (i.e. Temp)
bool
env_sample_callback(repeating_timer_t *rt);


// --------------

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
        // unused currently
        .targetSamplingFrequencyHz = 1
    }
>;

// TODO: Add thread that
// watches serial input for set-time commands.
// Might also do the display sometime, perhaps.

using ExternalReferenceClock = clocksource::External<config::referenceClockPin,
                                                     config::referenceClockFrequency>;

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

    ExternalReferenceClock externalClockSource{config::referenceClockDiffPin};   // init only now. It uses PIO.
    // This will block forever
    // externalSourceTest(externalClockSource, display);

    BME280 bme{setupTempI2c()};
    // this will block forever
    // bmeTest(bme);

    uart_inst_t* const commandPort = setupCommandPort();
    // uartTest(commandPort);
    uart_inst_t* const loggingPort = setupLogPort();
    // uartTest(loggingPort);

    CSVLogger logger{loggingPort};   // with default config
    AbsoluteTimeManager time{};
    CommandParser commandParser{time, display};

    while (!bme.init())
    {
        printf("Could not init BME280.\n");
        display.showError("Could not init BME280");
    }

    // negative timeout means exact delay (rather than delay between callbacks)
    if (!add_repeating_timer_ms(-2000, env_sample_callback, NULL, &environment_sample_timer))
    {
        printf("Failed to add enviroment sampling timer\n");
        display.showError("Failed to add enviroment sampling timer");
    }

    TheFork forkFeedback{};

    // -- init done --

    static constexpr size_t printHeaderEveryNLines = 60 * (config::periodsPerMeasurement / config::expectedOscFreq);

    // Used for temperature sensing
    std::expected<BME280::EnvironmentMeasurement, std::string_view> lastEnvironmentSample = bme.readEnvironment();
    // Used for detection of "no fork signal"
    absolute_time_t lastValidForkSampleTime = get_absolute_time();

    Estimator timeEstimator{
        PolynomCalc{config::temperatureCalibrationPolynom},
        PolynomCalc{config::tempRateCalibrationPolynom},
        Damper{config::dampFactor}
    };

    display.showInfo("InitDone");

    // main bigloop: get samples, estimate, print.
    while(true)
    {
        // TODO: `update` from separate thread, and especially setting the Output in a separate thread!
        const auto& pllState = forkFeedback.update();
        const auto forkMeasurement = forkFeedback.getSignal();

        if (not pllState.isLocked())
        {
            // FIXME: This logic is not yet correct

            // --- check whether there was nothing for too long
            const auto diff = absolute_time_diff_us(lastValidForkSampleTime, get_absolute_time());
            if (diff > config::expectedMaxCycleTime)
            {
                display.showError("NoSignal");
                status.noSignal();
            }

            // --------------------------------------------------------------
            // No new Measurement, but not timed out either.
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
        else
        {
            // We got a sample
            lastValidForkSampleTime = get_absolute_time();
        }

        const auto maybeExternalReference = externalClockSource.getTimeSinceReferenceStable_us();

        // Set status "default", will be overwritten later if something errored
        status.expectedFrequency(maybeExternalReference.has_value());


        if (shouldSampleEnvironment)
        {
            // somewhen the timer fired
            const auto maybeCurrentEnv = bme.readEnvironment();
            if (maybeCurrentEnv)
            {
                lastEnvironmentSample = maybeCurrentEnv;
                shouldSampleEnvironment = false;
            }
            else
            {
                // FIXME: Sometimes, when I2C transmission somehow failed,
                // This is repeatedly shown.
                printf("Temp: %.*s\n",
                    static_cast<int>(maybeCurrentEnv.error().length()),
                    maybeCurrentEnv.error().data());
                display.showError("Err Temp");
                display.showError(maybeCurrentEnv.error());
                status.invalidTempReading();
                // (only) on timeout, we expect a stuck I2C bus, but we'll do it always.
                recoverTempI2c();
                printf("Tried to recover I2c bus.\n");
                // This will re-set the read request.
                // (only) necessary on "got default value", but we'll do it anyways.
                bme.init();
                printf("Inited BME\n");
            }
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
        else if (!lastEnvironmentSample)
        {
            // we never had a valid reading
            status.invalidTempReading();
            display.showError("No Temp Yet");
            display.showError(lastEnvironmentSample.error());
            printf("Temp: %.*s\n",
                    static_cast<int>(lastEnvironmentSample.error().length()),
                    lastEnvironmentSample.error().data());
            continue;
        }

        {
            // we effectively skipped all unexpected samples.
            // Now: Estimate! and print.

            // ------ The Interesting Thing ------
            // FIXME: Previously the fact that we have something meant we advanced "numSamples" into the future.
            // Now we should either limit by checking forkMeasurement, or add the actual numCycles to this measurement function call!
            const double delta = timeEstimator.consumeNextMeasurement(lastEnvironmentSample->temperature_centidegree);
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

            if (lastEnvironmentSample)
            {
                display.setTemperature_deg(lastEnvironmentSample->getTemperatureDegree());
            }
            else
            {
                display.setTemperature_deg(std::nullopt);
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
                                *lastEnvironmentSample);
            // ------------------------------------
        }
    }

    return 0;
}

bool
env_sample_callback(repeating_timer_t*)
{
    // as simple as it gets. Is not realtime-critical.
    shouldSampleEnvironment = true;
    return true; // keep repeating
}
