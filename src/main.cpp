#include <include/config.hpp>
#include <lib/led.hpp>
#include <mcp23017.h>

#include "ddf.hpp"
#include "display.hpp"
#include "csvlogger.hpp"
#include "command.hpp"
#include "clock.hpp"

// #include "tests.hpp"

#include <pico/stdlib.h>
#include <pico/multicore.h>

#include <cstddef>
#include <stdio.h>
#include <cinttypes>
#include <array>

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

    uart_inst_t* const commandPort = setupCommandPort();
    // uartTest(commandPort);
    uart_inst_t* const loggingPort = setupLogPort();
    // uartTest(loggingPort);

    CSVLogger logger{loggingPort};   // with default config

    Clock clock{display, status};
    CommandParser commandParser{clock.getTimeManager(), display};

    // ----- init

    clock.initialize();

    // -- init done --
    display.showInfo("InitDone");


    // main bigloop: get samples, estimate, print.
    while(true)
    {
        const auto maybeLog = clock.update();
        if (maybeLog)
        {
            const Clock::LogPoint& logPoint = *maybeLog;
            // TODO
            // // ----- emit measurements to log -----
            // // TODO: Update logger to contain the new interesting values
            // logger.addDataPoint(newForkMeasurement.fork_counts_delta,
            //                     // Hmm, somehow pass more globally / explicitly the native resolution of this counter.
            //                     std::chrono::duration<uint32_t, std::micro>(newForkMeasurement.internalDeltaT).count(),
            //                     maybeExternalReference,
            //                     delta,
            //                     time.getElapsedTimeSinceBoot_us(),
            //                     timeEstimator.getEstimatedForkTemperature(),
            //                     currentDriftSinceBoot_us,
            //                     envMeasurement);
            // // ------------------------------------

            if (not logPoint.fork.pllState.isLocked())
            {
                // TODO: Once out of lock, reset absolute time?
                // Or display a "has lost lock" led until re-set (of time).
                // mAbsTime.notifyLoss();
                display.showError("No Lock");
                status.noSignal();
            }
            else
            {
                // Handling sanity of measured values
                // This is based on internal reference, because precision is not important
                if (logPoint.fork.getFrequency_Hz() > (clogg::expectedForkFreq + clogg::expectedDeviation))
                {
                    display.showError("fTooLow");
                    status.tooLowFrequency();
                    printf("Fork frequency too low: %luHz\n", logPoint.fork.getFrequency_Hz());
                    return {};
                }
                else if (logPoint.fork.getFrequency_Hz() < (clogg::expectedForkFreq - clogg::expectedDeviation))
                {
                    display.showError("fTooHigh");
                    status.tooHighFrequency();
                    printf("Fork frequency too high: %luHz\n", logPoint.fork.getFrequency_Hz());
                    return {};
                }
            }

            // --- print current time to screen ---
            display.setElapsedTimeSinceBoot_us(logPoint.time.estimatedTimeSinceBoot_us);
            display.setCurrentDrift_us(logPoint.time.driftSinceLastUpdate_us);
            if (logPoint.time.estimatedAbsoluteTime_us.has_value())
            {
                display.setAbsoluteTime_us(*logPoint.time.estimatedAbsoluteTime_us);
            }
            display.update();
        }
        else
        {
            // We have time to spare. TODO: Soft scheduler?

            // ----------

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
                continue;
            }

            // ----------
        }
    }

    return 0;
}
