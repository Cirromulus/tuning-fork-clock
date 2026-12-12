#pragma once

// For EnvironmentMeasurement.
// This include is not well for separation of concerns
#include <lib/bme280.hpp>
#include "serial.hpp"
#include <include/types.hpp>

#include <pico/stdlib.h>
// #include <chrono>
#include <cstdio>
#include <cstddef>


// what to print.
struct LoggerConfig
{
    bool period = true;
    bool periodExternal = true;
    bool bmeData = true;
    bool estimations = true;
    bool humanReadables = false;
    bool differenceToInternal = true;
    size_t headerEveryNumLines = 100;
    // TODO: Handle for different serials
};

class CSVLogger
{
public:
    using Period_counts = uint32_t;
    
    // TODO: Add abstraction layer to uart to not have the dependency here
    constexpr CSVLogger(uart_inst_t* output, LoggerConfig const& config = LoggerConfig{})
        : mConfig{config}, mCurrentLine{0}, mSerial{output}
    {
    }

    void addDataPoint(const double fork_periods,
                      const Period_counts& periodInternal_counts,
                      const std::optional<Period_counts> periodExternal_counts,
                      const Period_counts& estimatedPeriodInternal_counts,
                      const AbsDuration& estimatedTimeSinceBoot_us,
                      const double& estimatedForkTemp_deg,
                      const DiffDuration& estimatedDrift_us,
                      const BME280::EnvironmentMeasurement& bmeData)
    {
        // I would like to make that more generic. Enum -> Type & member translation with templates?
        if (mConfig.period)
        {
            mSerial.print("%lu", fork_periods);
            mSerial.print("%lu", periodInternal_counts);
        }
        if (mConfig.periodExternal)
        {
            mSerial.print(",%lu", periodExternal_counts.value_or(0));
        }
        if (mConfig.bmeData)
        {
            mSerial.print(",%ld,%lu,%lu",
                bmeData.temperature_centidegree,
                bmeData.pressure_q23_8,
                bmeData.humidity_q22_10);
        }
        if (mConfig.estimations)
        {
            mSerial.print(",%lu,%llu,%f", estimatedPeriodInternal_counts, estimatedTimeSinceBoot_us, estimatedForkTemp_deg);
        }
        if (mConfig.humanReadables)
        {
            const double fork_per_internal = fork_periods / periodInternal_counts;
            constexpr double internal_osc_frequency = 1'000'000;    // FIXME: Remove hardcoded value 
            mSerial.print(",%f,%ld,%lu,%lu",
                    fork_per_internal * internal_osc_frequency,
                    bmeData.getTemperatureDegree(),
                    bmeData.getPressurePa(),
                    bmeData.getHumidityPercentRH());
        }
        if (mConfig.differenceToInternal)
        {
            mSerial.print(",%lld", estimatedDrift_us);
        }

        mSerial.print ("\r\n");

        if (mCurrentLine % mConfig.headerEveryNumLines == 0)
        {
            emitHeader();
        }
        mCurrentLine++;
    }

private:
    void
    emitHeader() const
    {
        if (mConfig.period)
        {
            mSerial.print ("Fork Periods [count]");
            mSerial.print ("Internal Osc Periods [count]");
        }
        if (mConfig.periodExternal)
            mSerial.print ("External Osc Periods [count]");
        if (mConfig.bmeData)
            mSerial.print (", Temperature [0.01 DegC], Pressure [2^(-8) Pa], Humidity [2^(-10) %RH]");
        if (mConfig.estimations)
        {
            mSerial.print (", Estimated Fork duration [fork_counts / internal_osc_counts]");
            mSerial.print (", Estimated elapsed time [us]"
                    ", Current Fork Temperature Estimation [0.01 DegC]"
                    ", Current Period Estimation [us]");
        }
        if (mConfig.humanReadables)
            mSerial.print (", Current Frequency [Hz], Temperature [DegC], Pressure [Pa], Humidity [%RH]");
        if (mConfig.differenceToInternal)
            mSerial.print (", Difference to internal time [us]");
        mSerial.print ("\r\n");
    }

    LoggerConfig mConfig;
    size_t mCurrentLine;
    mutable Serial mSerial;


};