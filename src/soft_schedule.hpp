#pragma once

#include <chrono>

template <typename ClockSource>
class SoftSchedule
{
public:
    using Duration = typename ClockSource::duration;
    using TimePoint = typename ClockSource::time_point;

    constexpr
    SoftSchedule(ClockSource const& clock, Duration const& period)
        : mClock(clock),
          mPeriod(period),
          mNextTrigger(clock.now())
    {
    }

    constexpr
    Duration
    timeSinceTrigger() const
    {
        return mClock.now() - mNextTrigger;
    }

    constexpr
    bool
    shouldTrigger() const
    {
        return timeSinceTrigger() >= std::chrono::seconds(0);
    }

    void
    scheduleNext()
    {
        // printf("Scheduling next.\n");
        // printf("\tLast trigger: %lld\n", mNextTrigger.time_since_epoch().count());
        // printf("\tNow: %lld\n", mClock.now().time_since_epoch().count());
        // printf("\tDiff: %lld\n", timeSinceTrigger().count());
        while(shouldTrigger())
        {
            // this will skip samples if we did not get scheduled
            // for more than one samples
            // (instead of "catching up" and producing many unnecessary samples)
            // printf("\tadding period %lld\n", mPeriod.count());
            mNextTrigger += mPeriod;
        }
        // printf("Next trigger: %lld\n", mNextTrigger.time_since_epoch().count());
        // printf("\tIn: %lld\n", timeSinceTrigger().count());
    }

    // /tparam reset false: will not reset last trigger. May fire immediately after update.
    template <bool reset = false>
    void
    setPeriod(Duration const& period)
    {
        mPeriod = period;
        if constexpr (reset)
        {
            scheduleNext();
        }
    }

private:
    ClockSource const& mClock;
    Duration mPeriod;
    TimePoint mNextTrigger;
};