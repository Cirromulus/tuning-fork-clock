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

            // Perhaps decouple display update? Will probably work like this anyway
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
