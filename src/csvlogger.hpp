#pragma once

// For EnvironmentMeasurement.
// This include is not well for separation of concerns
#include <lib/bme280.hpp>
#include "clock.hpp"

#include <pico/stdlib.h>
#include <ostream>
#include <cstddef>


// what to print.
struct LoggerConfig
{
    bool period = true;
    bool timestamps = true;
    bool bmeData = true;
    bool estimations = true;
    bool humanReadables = false;
    bool differenceToInternal = true;
    bool pllState = true;
    size_t headerEveryNumLines = 100;
    // TODO: Handle for different serials
};

class CSVLogger
{
public:
    using Period_counts = uint32_t;
    
    // TODO: Add abstraction layer to uart to not have the dependency here
    constexpr CSVLogger(std::ostream& output, LoggerConfig const& config = LoggerConfig{})
        : mConfig{config}, mCurrentLine{0}, mOstream{output}
    {
    }

    void
    addDataPoint(Clock::LogPoint const& s);

private:
    void
    emitHeader();

    template <typename T>
    void
    add(T&& t)
    {
        mOstream << std::forward<T>(t) << ",";
    }

    void
    endline()
    {
        mOstream << std::endl;
    }

    LoggerConfig mConfig;
    size_t mCurrentLine;
    std::ostream& mOstream;
};