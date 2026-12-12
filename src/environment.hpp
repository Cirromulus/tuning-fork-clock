#pragma once

#include <lib/bme280.hpp>
#include <lib/led.hpp>

#include <expected>

#include "soft_schedule.hpp"
#include "display.hpp"
// This should / could be abstracted away
#include "ddf.hpp"
#include <stdio.h>

namespace enviroment
{

using Measurement = BME280::EnvironmentMeasurement;
using MaybeMeasurement = std::expected<Measurement, std::string_view>;

template <typename ClockSource>
class SampleManager
{
public:
    SampleManager(ClockSource const& clock,
                  Status& status,
                  ClockDisplay& display,
                  ClockSource::duration const& samplePeriod) : 
                mSchedule(clock, samplePeriod),
                mSensor(setupTempI2c()),
                mStatus(status),
                mDisplay(display),
                mLastMeasurement()
    {}

    // Blocks for as long as the sensor is not ready.
    void
    initBlocking()
    {
        while (not mSensor.init())
        {
            printf("Could not init BME280.\n");
            mDisplay.showError("Could not init BME280");
        }
        while(not measure())
        {
            printf("No valid measurement of BME280 yet.\n");
            mDisplay.showError("No Env Measurement Yet");
        }
    }

    constexpr
    Measurement const&
    getLast() const
    {
        return mLastMeasurement;
    }
    
    // Will update only if the time has come.
    // Poll frequently (or not. I'm not your Mom!)
    Measurement const&
    maybeUpdate()
    {
        if (mSchedule.shouldTrigger())
        {
            if (measure())
            {
                mSchedule.scheduleNext();
            }
            // else: will be re-tried immediately next
        }
        return getLast();
    }

private:
    
    //  @return false if measurement did not succeed
    bool
    measure()
    {
        const auto maybeCurrentEnv = mSensor.readEnvironment();
        if (maybeCurrentEnv)
        {
            mLastMeasurement = *maybeCurrentEnv;
            mDisplay.setTemperature_deg(maybeCurrentEnv->getTemperatureDegree());
            return true;
        }
        else
        {
            mDisplay.setTemperature_deg(std::nullopt);
            
            // FIXME: Sometimes, when I2C transmission somehow failed,
            // This is repeatedly shown.
            printf("Temp: %.*s\n",
                static_cast<int>(maybeCurrentEnv.error().length()),
                maybeCurrentEnv.error().data());
            mDisplay.showError("Err Temp");
            mDisplay.showError(maybeCurrentEnv.error());
            mStatus.invalidTempReading();
            // (only) on timeout, we expect a stuck I2C bus, but we'll do it always.
            recoverTempI2c();
            printf("Tried to recover I2c bus.\n");
            // This will re-set the read request.
            // (only) necessary on "got default value", but we'll do it anyways.
            mSensor.init();
            printf("Re-Inited BME\n");
            return false;
        }
    }

    SoftSchedule<ClockSource> mSchedule;

    // Could be templated someday
    BME280 mSensor;

    Status& mStatus;
    ClockDisplay& mDisplay;

    Measurement mLastMeasurement;
};

} // namespace enviroment