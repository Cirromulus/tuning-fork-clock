#pragma once

#include <include/types.hpp>

#include "absolute_time.hpp"

#include <iostream>
#include <string_view>
#include <limits>
#include <cmath>
#include <cstdio>
#include <optional>
#include <expected>
#include <functional>
#include <cctype>
#include <time.h>

class TimeParser
{
    static constexpr std::optional<uint8_t>
    convertCharacterToNumber(char c)  // convert individual ASCII character to interger
    {
        if (c >= '0' && c <= '9')
        {
            return (c - '0') + 0;
        }
        return std::nullopt;
    }

    static constexpr std::expected<uint64_t, std::string_view>
    stringToInt(const std::string_view& input)
    {
        if (input.size() == 0)  // sanity check if there is any data in the Slice
        {
            return std::unexpected("empty parse string");
        }
        uint64_t result = 0;

        // This constant defines the maximal value that can still be multiplied with 'base' and
        // contained in the <uint64_t>-Range.
        constexpr uint64_t maxSafeMultiplicationValue = std::numeric_limits<uint64_t>::max() / 10;

        // check for negative input
        if (input[0] == '-')
        {
            return std::unexpected("Encountered minus sign: I don't care for the past");
        }

        for (const auto& c : input)  // converting character in buffer to one integer
        {
            // multiplication overflow check here
            // It checks if 'result' does not exceed 'maxSafeMultiplicationValue' and therefore can be
            // multiplied with 'base' without causing an overflow.
            if (result > maxSafeMultiplicationValue)
            {
                return std::unexpected("Integer overflow: Mult");
            }

            const auto maybeNextNumber = convertCharacterToNumber(c);
            if (!maybeNextNumber.has_value())
            {
                return std::unexpected("Encountered invalid character");
            }

            // additon overflow check here
            // Checks if the remaining space in the <AbsDuration> range is bigger than the number to add.
            // This makes sure that the new result fits into the <AbsDuration> range.
            const uint8_t& currentDigit = maybeNextNumber.value();

            if ((std::numeric_limits<AbsDuration>::max() - result) < currentDigit)
            {
                return std::unexpected("Integer overflow: Add");
            }

            result *= 10;
            result += currentDigit;
        }

        return result;
    }


public:
    constexpr
    TimeParser() : mWritePointer{0}, mParseBuffer{}
    {
    }

    // returns "maybe" an error explanation
    constexpr
    std::optional<std::string_view>
    consume_character_ms(const char& chr)
    {
        if (chr < '0' || chr > '9')
        {
            return "char not a number";
        }
        mParseBuffer[mWritePointer] = chr;
        mWritePointer++;
        if (mWritePointer >= mParseBuffer.size())
        {
            // We have wrapped. That should not happen.

            mWritePointer = 0;
            return "Too many characters";
        }
        return {};
    }

    constexpr
    std::expected<AbsDuration, std::string_view>
    parseBuffer()
    {
        if (mWritePointer < 4)
        {
            // We expect to be at least one second away from 1970
            return std::unexpected("Too small value");
        }
        const auto maybeParsedTime = stringToInt(std::string_view(mParseBuffer.begin(), mWritePointer));
        reset();
        return maybeParsedTime;
    }

    constexpr
    void
    reset()
    {
        mWritePointer = 0;
        mParseBuffer.fill(0);   // not really necessary
    }

private:
    static constexpr size_t max_uint64_digits = ceil(log10(std::numeric_limits<AbsDuration>::max()));
    static constexpr std::string_view expected_format {"1746090482222"};    // ms
    static_assert(max_uint64_digits >= expected_format.size());

    size_t mWritePointer;
    std::array<char, max_uint64_digits + 1> mParseBuffer;
};

// static_assert(*TimeParser::convertCharacterToNumber('3') == 3);

// ----------------------------------------------------------

class TimeZoneParser
{
public:
    // Weird but we need the zero delimiter for setenv TZ
    struct StringWithLength
    {
        const char* str;
        size_t size;
    };

    constexpr
    bool
    consumeCharacter(char c)
    {
        mStringBuffer[mPointer] = c;
        mPointer++;
        if (mPointer >= mStringBuffer.size() - 1) // for zero delimiter
        {
            return false;
        }
        return true;
    }

    constexpr
    void
    reset()
    {
        mPointer = 0;
    }

    constexpr
    StringWithLength
    get()
    {
        // Currently no validation, because I don't know the complete list
        mStringBuffer[mPointer] = 0;
        return {mStringBuffer.data(), mPointer};
    }

private:
    size_t mPointer{0};
    std::array<char, 11+1> mStringBuffer;
};

// ----------------------------------------------------------

class CommandParser
{
    enum class ParseState
    {
        timestamp,
        timezone
        // TODO: enable/disable logging?
    };

public:
    constexpr
    CommandParser(std::istream& input,
                  std::ostream& output,
                  AbsoluteTimeManager& timeManagerReference)
                  : istream(input),
                    ostream(output),
                    timeManager{timeManagerReference}
    {
    }

    // @return true if time was set sucessfully
    inline
    bool
    tryConsumeNextChar()
    {
        char chr;

        if (not istream.get(chr))
        {
            // retry on EOF, which is the intended behavior for checking individual chars
            istream.clear();
            return false;
        }

        // writeback
        ostream << chr; // << "(0x" << std::hex << +chr << std::dec << ")" << std::endl;

        // currently, there is only one command,
        // so there is no need for a header.
        // But here it would be checked with a switch and state.

        if (chr == ' ')
        {
            // transition from timestamp
            if (mState == ParseState::timezone)
            {
                ostream << "Spurious space. Press Enter to apply.";
                reset();
                return false;
            }
            // else
            mState = ParseState::timezone;
            ostream << std::endl << "Now at timezone" << std::endl;
            return false;
        }

        if (chr == '\n' || chr == '\r')
        {
            // see that as an "apply"
            const auto [tzString, len] = mTzParser.get();
            if (len == 0)
            {
                ostream << "Empty timezone identifier." << std::endl;
                reset();
                return false;
            }
            // else
            ostream << "Setting timezone '" << tzString << "'" << std::endl;
            setenv("TZ", tzString, 1);
            // I currently don't know a way to check for success / correct timezone
            tzset();

            const auto maybeParsedTime_ms = mTimeParser.parseBuffer();
            if (not maybeParsedTime_ms)
            {
                ostream << "Could not parse timestamp: " << maybeParsedTime_ms.error() << std::endl;
                reset();
                return false;
            }
            // else: could parse it!

            // OK is the magic ACK value for the settime.py script
            ostream << "Applying timestamp " << *maybeParsedTime_ms << ": OK" << std::endl;

            // Was clocksource::Internal::getTimeSinceReferenceStable_us()
            // TODO: Decide whether to use abstraction again? Perhaps interface to std::duration?
            timeManager.setAbsoluteTime_ms(*maybeParsedTime_ms, time_us_64());

            reset();
            return true;
        }

        // any other char

        if (!isprint(chr))
        {
            // ignore unprintables and \r for now
            ostream << "ignoring unprintable char (0x" << std::hex << +chr << std::dec << ")" << std::endl;
            return false;
        }
        switch (mState)
        {
        case ParseState::timestamp:
            if (const auto maybeParseError = mTimeParser.consume_character_ms(chr))
            {
                ostream << "Could not consume time character ";
                ostream << "'" << chr << " (" << std::hex << +chr << std::dec << ")'";
                ostream << ": " << *maybeParseError;
                reset();
                return false;
            }
            break;
        case ParseState::timezone:
            if (!mTzParser.consumeCharacter(chr))
            {
                ostream << "Could not consume timezone character ";
                ostream << "'" << chr << " (" << std::hex << +chr << std::dec << ")'";
                reset();
                return false;
            }
        }

        return false;
    }

private:
    void
    reset()
    {
        ostream << std::endl << "reset" << std::endl;
        ostream << "Expecting timestamp" << std::endl;
        mState = ParseState::timestamp;
        mTimeParser.reset();
        mTzParser.reset();
    }

    std::istream& istream;
    std::ostream& ostream;
    ParseState mState;

    AbsoluteTimeManager& timeManager;
    TimeParser mTimeParser;
    TimeZoneParser mTzParser;

    // std::array<char, 128> mPrintBuffer;
};

