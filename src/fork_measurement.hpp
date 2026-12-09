#pragma once

#include "clock_internal.hpp"

#include <lib/pll/pll.hpp>

#include <hardware/gpio.h>
#include <hardware/adc.h>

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

struct Parameters
{
    // ADC Allowable GPIO numbers are 26 to 29 inclusive on RP2040 or RP2350A, 40-48 inclusive on RP2350B
    unsigned sensePin;
    // This may be a normal binary GPIO
    unsigned drivePin;

    pll::Parameters pllParams;

    // At which frequency the PLL should try to measure the input signal
    // FIXME: Not yet used.
    double targetSamplingFrequencyHz;
};

template<Parameters params>
class Fork
{
    using ThePll = PLL<InternalOscClock, params.pllParams>;
public:
    Fork() : mPll{mClock}
    {
        setup_gpio();
    }

    constexpr
    pll::Signal
    getSignal()
    {
        return mPll.get();
    }

    constexpr
    ThePll::State const&
    update()
    {
        return mPll.update(adc_read());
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
    }

    InternalOscClock mClock;
    ThePll mPll;
};

} // namespace forg