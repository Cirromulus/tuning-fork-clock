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
        mFork{mClock, clogg::updateEstimationEvery},
        // TODO: Remove need for status / display passing here
        mEnvMeasurement(mClock, status, display, clogg::measureEnvEvery),
        mPeriodEstimator{
            PolynomCalc{clogg::temperatureCalibrationPolynom},
            PolynomCalc{clogg::tempRateCalibrationPolynom},
            Damper{clogg::dampFactor}
        }
    {
    }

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
    // Get external reference at the same time as we end one integration phase
    const auto maybeExternalReference_us = mExternalClock.getTimeSinceReferenceStable_us();
    const auto internalReference_us = time_us_64();
    const auto maybeNewForkMeasurement = mFork.maybeGetNextPeriod();
    if (not maybeNewForkMeasurement)
    {
        // this is soft-scheduled. "Now is not the time to use that"
        return {};
    }
    const auto& newForkMeasurement = *maybeNewForkMeasurement;

    const BME280::EnvironmentMeasurement& envMeasurement = mEnvMeasurement.getLast();

    // ------ The Interesting Thing ------
    // FIXME: Previously the fact that we have something meant we advanced "numSamples" into the future.
    // Now we should either limit by checking forkMeasurement, or add the actual numCycles to this measurement function call!
    const double delta = mPeriodEstimator.consumeNextMeasurement(envMeasurement.temperature_centidegree);
    mAbsTime.increaseDelta_us(delta);
    // -----------------------------------

    const AbsDuration estimatedTimeSinceBoot_us = mAbsTime.getElapsedTimeSinceBoot_us();
    const AbsDuration referenceTimeSinceBoot_us = maybeExternalReference_us.value_or(internalReference_us);
    const DiffDuration currentDriftSinceBoot_us = referenceTimeSinceBoot_us - estimatedTimeSinceBoot_us;
    const auto maybeAbsoluteTime_us = mAbsTime.getAbsoluteTime_us();
    const auto maybeDriftWhenTimeWasSet_us = mAbsTime.getDriftWhenAbsoluteTimeWasSet_us();
    const DiffDuration driftSinceAbsoluteTimeWasSet_us = currentDriftSinceBoot_us - maybeDriftWhenTimeWasSet_us.value_or(0);

    return LogPoint {
        .fork = newForkMeasurement,
        .env = envMeasurement,
        .estimatedCorrectedDuration_us = delta,
        .time = {
            .internalReferenceTimestamp_us = internalReference_us,
            .externalReferenceTimestamp_us = maybeExternalReference_us.value_or(0),
            .estimatedTimeSinceBoot_us = estimatedTimeSinceBoot_us,
            .driftSinceLastUpdate_us = driftSinceAbsoluteTimeWasSet_us,
            .estimatedAbsoluteTime_us = maybeAbsoluteTime_us,
        },
        .hasExternalReference = maybeExternalReference_us.has_value()
    };
}
