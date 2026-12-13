#pragma once

#include <include/types.hpp>

#include <array>
#include <string_view>
#include <optional>

// -----------------------------------------------------------

class AbsoluteTimeManager
{
public:
    struct MixedPrecisionTime
    {
        AbsDuration mMicroseconds;
        double mSubMicroseconds; // the fraction after the decimal

        constexpr
        MixedPrecisionTime(const AbsDuration& microseconds = 0, const double& subMicroseconds = 0)
            : mMicroseconds{microseconds}, mSubMicroseconds{subMicroseconds}
        {
            normalize();
        }

        constexpr
        operator const AbsDuration&() const
        {
            return mMicroseconds;
        }

        constexpr
        MixedPrecisionTime operator+(const AbsDuration& microseconds) const
        {
            return MixedPrecisionTime{mMicroseconds + microseconds, mSubMicroseconds};
        }

        constexpr
        MixedPrecisionTime operator+(const double& microseconds) const
        {
            return MixedPrecisionTime{mMicroseconds, mSubMicroseconds + microseconds};
        }

        constexpr
        void operator+=(const AbsDuration& microseconds)
        {
            *this = *this + microseconds;
        }

        constexpr
        void operator+=(const double& microseconds)
        {
            *this = *this + microseconds;
        }

    private:
        constexpr void
        normalize()
        {
            // TODO: Use full subMicrosecond precision and only roll over on whole Microsecond!
            const AbsDuration subMicrosRounded = llround(mSubMicroseconds);
            mMicroseconds += subMicrosRounded;
            mSubMicroseconds = mSubMicroseconds - subMicrosRounded;
        }
    };

    struct AbsoluteTimeSet
    {
        AbsDuration timestamp_us;
        // This is only for tracking the drift since setting absolute time.
        // Not really necessary for this function.
        std::optional<DiffDuration> driftSinceBootUntilUpdate_us;
    };

public:
    constexpr
    void
    setAbsoluteTime_ms(const uint64_t& abs_ms, const std::optional<uint64_t>& maybeTrueBootTime_us = std::nullopt)
    {
        // This resets current delta to count from last abs update
        const std::optional<DiffDuration> maybeCurrentDrift_us =
            maybeTrueBootTime_us.transform([this](const DiffDuration& trueBootTime_us){ return trueBootTime_us - getElapsedTimeSinceBoot_us();});
        mAbsoluteTime = AbsoluteTimeSet{abs_ms * 1'000, maybeCurrentDrift_us};

        mElapsedTimeSinceAbsolute_us = 0;
    }

    constexpr
    void
    increaseDelta_us(const double& delta)
    {
        mElapsedTimeSinceAbsolute_us += delta;
        mElapsedTimeSinceBoot_us += delta;
    }

    constexpr
    std::optional<AbsDuration>
    getAbsoluteTime_us() const
    {
        if (mAbsoluteTime)
        {
            return mAbsoluteTime->timestamp_us + mElapsedTimeSinceAbsolute_us;
        }
        return std::nullopt;
    }

    constexpr
    std::optional<DiffDuration>
    getDriftWhenAbsoluteTimeWasSet_us() const
    {
        if (mAbsoluteTime && mAbsoluteTime->driftSinceBootUntilUpdate_us)
        {
            return *mAbsoluteTime->driftSinceBootUntilUpdate_us;
        }
        return std::nullopt;
    }

    // will be used when we don't have an absolute time set
    constexpr
    const AbsDuration&
    getElapsedTimeSinceBoot_us() const
    {
        return mElapsedTimeSinceBoot_us;
    }

private:
    // will stay constant once set (or re-set)
    std::optional<AbsoluteTimeSet> mAbsoluteTime{std::nullopt};

    // Offset to boot time
    MixedPrecisionTime mElapsedTimeSinceBoot_us{};
    // Offset to absolute time
    MixedPrecisionTime mElapsedTimeSinceAbsolute_us{};
};


// static_assert(AbsoluteTimeManager::MixedPrecisionTime{1, 0.4}.subMicroseconds() == 1.4);
static_assert(AbsoluteTimeManager::MixedPrecisionTime{1, 0.4} == 1);
static_assert((AbsoluteTimeManager::MixedPrecisionTime{1, 0.4} + .1) == 2);
static_assert((AbsoluteTimeManager::MixedPrecisionTime{1, 0.4} + 1.1) == 3);