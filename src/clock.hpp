#pragma once

#include "reference_clock_external.hpp"
#include "reference_clock_internal.hpp"
#include "fork_schedule.hpp"
#include "fork_feedback.hpp"
#include "absolute_time.hpp"
#include "estimator.hpp"
#include "environment.hpp"
#include "display.hpp"

#include <lib/pll/pll.hpp>
#include <lib/led.hpp>
#include <include/config.hpp>

#include <array>
#include <chrono>
#include <optional>

// TODO: Move to central point to instantiate at the last point??
namespace clogg // fugg, namespace clash with `clock_t clock (void);`
{
    
// the external reference
inline constexpr uint32_t referenceClockFrequency = 1'000'000;  // counts per second

/*
 * The last run of ./analysis/estimate.py:
Estimation for 2025-05-28_13-04-25_sensor_log.db (619487.946153 seconds)
Damp factor: 0.0032832224304482674
Factors for damped period estimation: [np.float64(985174.3597262433), np.float64(3.579194938902257), np.float64(-0.00038942541470154155)]
Factors for period error estimation based on temp gradient: [np.float64(-0.30233783483291354), np.float64(0.5111493052797728), np.float64(0.00605863137525046)]

Estimation for 2025-08-06_09-05-58_sensor_log_zwischenkopie.db (432769.614446 seconds)
Damp factor: 0.001893494029314581
Factors for damped period estimation:
9.885662144472119398e+05
1.213906162853203297e+00
8.097113008716144879e-06
Factors for period error estimation based on temp gradient:
-6.554192502536039244e-01
-1.555599069694961478e-01
2.188748997581093855e-02
 */

// The following values are taken from plot.py calculations. DIY if you want to change that.
inline constexpr std::array temperatureCalibrationPolynom {
    9.885662144472119398e+05, // Could be seen as "average"
    1.213906162853203297e+00, // Can be seen as temperature depencence
    8.097113008716144879e-06, // "nonlinearity" of temperature dependence
};

inline constexpr std::array tempRateCalibrationPolynom {
    -6.554192502536039244e-01, // this is a bit pointless? Its a constant error.
    -1.555599069694961478e-01,
    2.188748997581093855e-02
};

// This is not calibrated against an actual time difference,
// but instead was "trained" on the average sample time.
inline constexpr double dampFactor {0.001893494029314581};

// For now, the max latency of the seconds screen of one second is acceptable.
inline constexpr std::chrono::duration updateEstimationEvery = std::chrono::seconds(1);
inline constexpr std::chrono::duration measureEnvEvery = std::chrono::seconds(60);

inline constexpr double expectedForkFreq = 440;
inline constexpr double expectedDeviation = expectedForkFreq * .10;


inline constexpr forg::Parameters forkParameters {
    .sensePin = config::forkWatchPin,
    .drivePin = config::forkDrivePin,
    .debugPllUpdatePin = config::forkPllUpdateDebugPin,
    .pllParams = pll::Parameters
    {
        .centerFrequencyHz = clogg::expectedForkFreq,
        .loopBandwidthHz = 1.0,
        .loopBandwidthIfLockedHz = .25,
        .gain = 0.2,
        .gainIfLocked = 0.15,
        .maxFrequencyDeviationHz = clogg::expectedDeviation,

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
};

} // namespace clock;



// This class should integrate the handling of the clock face as well as setting time etc.
// Also instantiates the templates with config.
class Clock
{
    using TheExternalClock = clocksource::External<
                                config::referenceClockDiffPin,
                                clogg::referenceClockFrequency
                            >;

    using TheFork = forg::ForkFeedback<InternalOscClock, clogg::forkParameters>;
    using TheForkSchedule = forg::ForkSchedule<TheFork, InternalOscClock>;
    using TheSampleManager = enviroment::SampleManager<InternalOscClock>;
    using TheEstimator = decltype(
            Estimator{
                PolynomCalc{clogg::temperatureCalibrationPolynom},
                PolynomCalc{clogg::tempRateCalibrationPolynom},
                Damper{clogg::dampFactor}
            }
        );

public:
    struct LogPoint
    {
        struct TimeManagerMeasurement
        {
            AbsDuration internalReferenceTimestamp_us;
            AbsDuration externalReferenceTimestamp_us;
            AbsDuration estimatedTimeSinceBoot_us;
            DiffDuration driftSinceLastUpdate_us;
            // if we have set absolute time
            std::optional<AbsDuration> estimatedAbsoluteTime_us;
        };

        TheForkSchedule::Measurement fork;
        enviroment::Measurement env;
        double estimatedCorrectedDuration_us;
        TimeManagerMeasurement time;
        bool hasExternalReference;
    };

    Clock(ClockDisplay& display, Status& status);

    void
    initialize();

    std::optional<LogPoint>
    update();

    constexpr
    AbsoluteTimeManager&
    getTimeManager()
    {
        return mAbsTime;
    }

private:

    InternalOscClock mClock;
    TheExternalClock mExternalClock;   // init only now. It uses PIO.
    TheForkSchedule mFork{mClock, clogg::updateEstimationEvery};

    TheSampleManager mEnvMeasurement;
    TheEstimator mPeriodEstimator;
    AbsoluteTimeManager mAbsTime;
};