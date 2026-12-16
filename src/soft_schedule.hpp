#pragma once

#include <chrono>
// #include <iostream>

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
        // std::cout << "Scheduling next." << std::endl;
        // std::cout << "\tLast trigger: " << mNextTrigger.time_since_epoch() << std::endl;
        // std::cout << "\tNow: " << mClock.now().time_since_epoch() << std::endl;
        // std::cout << "\tDiff: " << timeSinceTrigger() << std::endl;
        while(shouldTrigger())
        {
            // this will skip samples if we did not get executed
            // for more than one sample length
            // (instead of "catching up" and producing many unnecessary samples)
            // But it still only adds instead of `now() + period` so that we get
            // on average the correct period (if we don't skip one)
            // std::cout << "\tadding period " << mPeriod << std::endl;
            mNextTrigger += mPeriod;
        }
        // std::cout << "Next trigger: " << mNextTrigger.time_since_epoch() << std::endl;
        // std::cout << "\tIn: " << timeSinceTrigger() << std::endl;
    }

    // TODO: Templated with functor?
    // so that this shouldTrigger() -> execute -> scheduleNext() is wrapped!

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