#pragma once

#include "fork_feedback.hpp"
#include "soft_schedule.hpp"

#include <optional>

namespace forg // fuggg
{

// TODO: Move?
template <typename ForkFeedback, typename ClockSource>
class ForkSchedule
{
    // Uff! Es kann nur einen geben!
    static inline ForkFeedback* globalForkForC = nullptr;

    // C function pointer for object oriented function call wrapper
    static void
    forkFeedbackFunction()
    {
        // FIXME: Do we want to have these checks in place?
        // Should only happen on boot
        if (globalForkForC != nullptr)
        {
            while(true)
            {
                globalForkForC->driveFeedback();
            }
        }
        else
        {
            printf("Error: globalForkForC variable not set. Could not start fork feedback!\r\n");
        }
    }

public:
    struct Measurement
    {
        // full cycles since last update
        uint32_t fork_counts_delta;
        double fork_phase_delta;

        // Important: using "native" precision instead of double.
        typename ClockSource::duration deltaT;
        
        typename ForkFeedback::ThePll::State pllState;
        pll::Signal pllSignal;

        // obviously only measured against internal reference clock
        constexpr
        double
        getFrequency_Hz() const
        {
            return pllSignal.frequencyHz;
        }
    };

    ForkSchedule(ClockSource const& clock,
                    typename ClockSource::duration const& updateEvery) :
        mClock(clock),
        mForkFeedback(clock),
        mUpdateSchedule(clock, updateEvery)
    {
        globalForkForC = &mForkFeedback;
    }

    void
    startFeedback()
    {
        multicore_launch_core1(forkFeedbackFunction);
    }

    std::optional<Measurement>
    maybeGetNextPeriod()
    {
        if (not mUpdateSchedule.shouldTrigger())
        {
            return {};
        }
        mUpdateSchedule.scheduleNext();

        const auto now = mClock.now();
        const auto signal = mForkFeedback.getSignal();

        const auto deltaT = now - mLastMeasureTime;
        mLastMeasureTime = now;

        const uint32_t cyclesSinceLastMeasurement = signal.numCycles - mLastSignal.numCycles;
        const double phaseSinceLastMeasurement = signal.phase - mLastSignal.phase;
        mLastSignal = signal;

        return Measurement{
            .fork_counts_delta = cyclesSinceLastMeasurement,
            .fork_phase_delta = phaseSinceLastMeasurement,
            .deltaT = deltaT,
            // just for outside logging / view
            .pllState = mForkFeedback.getPllState(),
            .pllSignal = signal,
        };
    }

private:
    ClockSource const& mClock;
    typename ClockSource::time_point mLastMeasureTime{};
    pll::Signal mLastSignal{0};

    ForkFeedback mForkFeedback;
    SoftSchedule<ClockSource> mUpdateSchedule{};
};


} // namespace forg // fuggg