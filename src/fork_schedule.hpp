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
            globalForkForC->driveFeedback();
        }
    }

public:
    struct Measurement
    {
        uint32_t fork_counts_delta;
        // Important: using "native" precision instead of double.
        typename ClockSource::duration internalDeltaT;
        
        typename ForkFeedback::ThePll::State pllState;

        // obviously only precise against internal clock
        constexpr
        double
        getFrequency_Hz() const
        {
            const auto deltaT_s = std::chrono::duration<double>(internalDeltaT).count();
            return fork_counts_delta / deltaT_s;
        }
    };

    ForkSchedule(ClockSource const& clock,
                    typename ClockSource::duration const& updateEvery) :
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
        const auto signal = mForkFeedback.getSignal();
        const auto timeSinceLastMeasurement = mUpdateSchedule.timeSinceTrigger();
        mUpdateSchedule.scheduleNext();

        const uint32_t cyclesSinceLastMeasurement = signal.numCycles - mLastForkCycles;
        mLastForkCycles = signal.numCycles;

        return Measurement{
            .fork_counts_delta = cyclesSinceLastMeasurement,
            .internalDeltaT = timeSinceLastMeasurement,
            .pllState = mForkFeedback.getPllState(),
        };
    }

private:
    uint32_t mLastForkCycles{0};

    ForkFeedback mForkFeedback;
    SoftSchedule<ClockSource> mUpdateSchedule{};
};


} // namespace forg // fuggg