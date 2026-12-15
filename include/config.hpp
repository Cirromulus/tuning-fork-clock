#pragma once

// For configuration instances
#include <hardware/i2c.h>
#include <hardware/uart.h>

#include <stddef.h>
#include <inttypes.h>

using Pin = unsigned;

struct I2cConfig
{
    Pin sda;
    Pin scl;
    i2c_inst_t* i2c_inst;
    uint32_t desiredBaudrate = 300'000;
};

struct UartConfig
{
    Pin rx;
    Pin tx;
    uart_inst_t* uart_inst;
    uint32_t desiredBaudrate = 230'400;
};

namespace config
{

// Near "GND" for less cable tangling
inline constexpr Pin forkWatchPin = 29;
inline constexpr Pin forkDrivePin = 28;
inline constexpr Pin forkPllUpdateDebugPin = 8;
inline constexpr Pin referenceClockPin = 9;
inline constexpr Pin referenceClockDiffPin = 10;
inline constexpr I2cConfig bme280 {.sda = 26, .scl = 27, .i2c_inst = i2c1};
inline constexpr I2cConfig mcp {.sda = 4, .scl = 5, .i2c_inst = i2c0};
// uart structs are actually reinterpret-casted and thus not constexval
inline const UartConfig settimePort {.rx = 13, .tx = 12, .uart_inst = uart0};
inline const UartConfig logPort = settimePort;  // Currently (or forever) we only have one outside port

} // namespace config