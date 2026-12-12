#include "clock.hpp"
#include <include/types.hpp>

using namespace std::literals;
using namespace forg; // fuggg
using namespace clocksource;
using namespace clogg;  // fugg


Clock::Clock(ClockDisplay& display,
             Status& status) :
        mClock(),
        mExternalClock(),
        mDisplay(display),
        mStatus(status),
        mFork{mClock, clogg::updateEstimationEvery},
        mEnvMeasurement(mClock, status, display, clogg::measureEnvEvery),
        mPeriodEstimator{
            PolynomCalc{clogg::temperatureCalibrationPolynom},
            PolynomCalc{clogg::tempRateCalibrationPolynom},
            Damper{clogg::dampFactor}
        }
    {}

void
Clock::initialize()
{
    mFork.startFeedback();

    // Blocks for as long as the sensor is not ready.
    mEnvMeasurement.initBlocking();

    
    // This will block forever
    // externalSourceTest(mExternalClock, display);

    // this will block forever
    // bmeTest(bme);
}

std::optional<Clock::LogPoint>
Clock::update()
{
    const auto maybeNewForkMeasurement = mFork.maybeGetNextPeriod();
    if (not maybeNewForkMeasurement)
    {
        // this is soft-scheduled. "Now is not the time to use that"
        return {};
    }
    const auto& newForkMeasurement = *maybeNewForkMeasurement;

    if (not newForkMeasurement.isLocked)
    {
        // TODO: Once out of lock, reset absolute time?
        // Or display a "has lost lock" led until re-set (of time).
        // mAbsTime.notifyLoss();
        mDisplay.showError("No Lock");
        mStatus.noSignal();
    }
    else
    {
        // Handling sanity of measured values
        // This is based on internal reference, because precision is not important
        if (newForkMeasurement.getFrequency_Hz() > (clogg::expectedForkFreq + clogg::expectedDeviation))
        {
            mDisplay.showError("fTooLow");
            mStatus.tooLowFrequency();
            printf("Fork frequency too low: %luHz\n", newForkMeasurement.getFrequency_Hz());
            return {};
        }
        else if (newForkMeasurement.getFrequency_Hz() < (clogg::expectedForkFreq - clogg::expectedDeviation))
        {
            mDisplay.showError("fTooHigh");
            mStatus.tooHighFrequency();
            printf("Fork frequency too high: %luHz\n", newForkMeasurement.getFrequency_Hz());
            return {};
        }
    }
    

    // ----
    
    const auto maybeExternalReference = mExternalClock.getTimeSinceReferenceStable_us();
    // Set status "default", will be overwritten later if something errored
    mStatus.expectedFrequency(maybeExternalReference.has_value());

    // ----
    
    const BME280::EnvironmentMeasurement& envMeasurement = mEnvMeasurement.getLast();

    // ------ The Interesting Thing ------
    // FIXME: Previously the fact that we have something meant we advanced "numSamples" into the future.
    // Now we should either limit by checking forkMeasurement, or add the actual numCycles to this measurement function call!
    const double delta = mPeriodEstimator.consumeNextMeasurement(envMeasurement.temperature_centidegree);
    mAbsTime.increaseDelta_us(delta);
    const DiffDuration currentDriftSinceBoot_us =
        mExternalClock.getTimeSinceReferenceStable_us()
                .value_or(time_us_64())
                - mAbsTime.getElapsedTimeSinceBoot_us();
    // -----------------------------------


    // --- print current time to screen ---
    mDisplay.setElapsedTimeSinceBoot_us(mAbsTime.getElapsedTimeSinceBoot_us());
    if (const auto maybeAbsoluteTime_us = mAbsTime.getAbsoluteTime_us())
    {
        mDisplay.setAbsoluteTime_us(*maybeAbsoluteTime_us);
        if (const auto maybeDriftSinceUpdate_us = mAbsTime.getDriftWhenAbsoluteTimeWasSet_us())
        {
            // if we have it, show drift since set of time.
            // FIXME: This decision probably should be done in the display itself.
            mDisplay.setCurrentDrift_us(currentDriftSinceBoot_us - *maybeDriftSinceUpdate_us);
        }
    }
    else
    {
        // No absolute time, show drift since boot
        mDisplay.setCurrentDrift_us(currentDriftSinceBoot_us);
    }

    return LogPoint {
        .measurement = newForkMeasurement
    };
}
