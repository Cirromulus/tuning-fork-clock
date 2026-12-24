#pragma once

#include "reference_clock_internal.hpp"

#include <lib/pll/pll.hpp>

#include <hardware/gpio.h>
#include <hardware/adc.h>
#include <pico/multicore.h>
#include <pico/mutex.h>

#include <optional>
#include <cmath>
#include <optional>

// namespace "fork" not possible because of function `fork(..)` lol
namespace forg
{

namespace detail
{

/* \if rp2040_specific
* On RP2040 0...3 are GPIOs 26...29 respectively. Input 4 is the onboard temperature sensor.
* \endif
* \if rp2350_specific
* On RP2350A 0...3 are GPIOs 26...29 respectively. Input 4 is the onboard temperature sensor.
* On RP2350B 0...7 are GPIOs 40...47 respectively. Input 8 is the onboard temperature sensor.
* \endif
*/
constexpr
uint
gpioToAdcOffs(uint gpio)
{
    return gpio - ADC_BASE_PIN;
}

} // namespace detail

// This might need to be done in PIO
template <double threshold = .1, double phaseOffset = 0>
struct FeedbackTiming
{
    constexpr
    bool
    static
    operator()(double const& inputPhase)
    {
        return (-std::cos(inputPhase + phaseOffset)) > threshold;
    }
};

struct Parameters
{
    // ADC Allowable GPIO numbers are 26 to 29 inclusive on RP2040 or RP2350A, 40-48 inclusive on RP2350B
    unsigned sensePin;
    // This may be a normal binary GPIO
    unsigned drivePin;

    // std::optional is not "structural" enough.
    // so: Magic value 0 -> don't use that pin
    unsigned debugPllUpdatePin;

    pll::Parameters pllParams;

    // feedback timing
    double threshold;
    double phaseOffset;
};


template<typename ClockSource, Parameters params>
class ForkFeedback
{
public:
    using ThePll = PLL<ClockSource, params.pllParams>;

    ForkFeedback(ClockSource const& clock) : mPll{clock}
    {
        setup_gpio();
        mutex_init(&mPllStateMutex);
        mutex_init(&mPllSignalMutex);
    }

    constexpr
    pll::Signal
    getSignal() const
    {
        mutex_enter_blocking(&mPllSignalMutex);
        const auto signal = mPll.get();
        mutex_exit(&mPllSignalMutex);
        return signal;
    }

    void
    driveFeedback()
    {
        mutex_enter_blocking(&mPllSignalMutex);
        const auto val = adc_read();
        if constexpr (params.debugPllUpdatePin != 0)
            gpio_put(params.debugPllUpdatePin, true);

        const typename ThePll::State state = mPll.update(val);
        // FIXME: The fork itself is _not_ ferromagnetic.
        // It will be pushed / pulled by a _change_ in magnetic field.
        // Currently, this drives the coil binary 0/1, so there is
        // a sudden, extreme change in field that nudges the fork.
        // However, this is not enough to start the fork.
        // It probably needs a sine wave to 1. get the fork started,
        // and 2. drive it with fewer overtones.
        // TODO: PWM with sine lookup and phase / frequency.
        // Ideally driven by DMA and only updated in phase / frequency
        // in this function, so that jitter is lower.
        gpio_put(params.drivePin, mFeedback(mPll.getLast().phase));
        mutex_exit(&mPllSignalMutex);

        if (mutex_try_enter(&mPllStateMutex, NULL))
        {
            mPllState = state;
            mutex_exit(&mPllStateMutex);
        }

        if constexpr (params.debugPllUpdatePin != 0)
            gpio_put(params.debugPllUpdatePin, false);
    }

    const ThePll::State
    getPllState() const
    {
        mutex_enter_blocking(&mPllStateMutex);
        const auto state = mPllState;
        mutex_exit(&mPllStateMutex);
        return state;
    }

private:
    static void
    setup_gpio()
    {
        adc_init();
        adc_gpio_init(params.sensePin);
        adc_select_input(detail::gpioToAdcOffs(params.sensePin));

        // TODO: Set ADC in free-running mode with target divisor, and 
        // 1. use ADC fifo, or
        // 2. DMA to work blockwise on it.
        // There will be a challenge to properly time the measurements.

        gpio_set_dir(params.sensePin, GPIO_IN);
        gpio_put(params.sensePin, 0);  // probably
        gpio_set_pulls(params.sensePin, false, true);    // "Weak" pulldown
        gpio_set_function(params.sensePin, GPIO_FUNC_SIO);

        // output
        gpio_init(params.drivePin);
        gpio_set_dir(params.drivePin, GPIO_OUT);
        gpio_put(params.drivePin, 0);

        // debug
        if constexpr (params.debugPllUpdatePin != 0)
        {
            gpio_init(params.debugPllUpdatePin);
            gpio_set_dir(params.debugPllUpdatePin, GPIO_OUT);
            gpio_put(params.debugPllUpdatePin, 0);
        }
    }

    mutable mutex_t mPllSignalMutex;
    ThePll mPll;
    FeedbackTiming<params.threshold, params.phaseOffset> mFeedback;

    mutable mutex_t mPllStateMutex;
    typename ThePll::State mPllState;
};

} // namespace forg