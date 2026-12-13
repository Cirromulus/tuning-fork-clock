#pragma once

#include <hardware/uart.h>
#include <pico/stdio.h>
#include <tusb.h>

#include <optional>
#include <array>
#include <cstdio>
#include <variant>

struct UsbCdc{};

class Serial
{
    using Output = std::variant<
        uart_inst_t*,
        UsbCdc
    >;
public:
    constexpr
    Serial(uart_inst_t* uart) : mOutput{uart}, mPrintBuffer{}
    {
    }

    constexpr
    Serial(UsbCdc usb = {}) : mOutput(usb), mPrintBuffer{}
    {
    }

    inline void
    print(const char c) const
    {
         std::visit([&c](auto output){ write(output, c); }, mOutput);
    }

    inline void
    print(const char* data) const
    {
        std::visit([&data](auto output){ write(output, data); }, mOutput);
    }

    template<class...Args>
    inline void
    print(const char* format, Args&&...args)
    {
        const auto maybeString = string(format, std::forward<Args>(args)...);
        print(maybeString.value_or("-- string too big error --"));
    }

    inline bool
    hasChar() const
    {
        return std::visit([](auto&& output){ return hasChar(output); }, mOutput);
    }

    inline char
    getChar() const
    {
        return std::visit([](auto&& output){ return getChar(output); }, mOutput);
        return 0;
    }

private:
    template<class...Args>
    std::optional<const char*>
    string(const char* format, Args&&...args)
    {
        const int chars = std::snprintf(mPrintBuffer.begin(), mPrintBuffer.size(), format, std::forward<Args>(args)...);
        if (chars > 0)
        {
            return mPrintBuffer.begin();
            // return std::string_view{mPrintBuffer.begin(), static_cast<unsigned int>(chars)};
        }
        else
        {
            return std::nullopt;
        }
    }

    // ----

    static void
    write(uart_inst_t* const uart, const char c)
    {
        uart_putc(uart, c);
    }

    static void
    write(UsbCdc, const char c)
    {
        stdio_putchar(c);
    }

    // ----

    static void
    write(uart_inst_t* const uart, const char* buf)
    {
        uart_puts(uart, buf);
    }

    static void
    write(UsbCdc, const char* buf)
    {
        stdio_puts_raw(buf);
    }

    // ----

    static bool
    hasChar(uart_inst_t* const uart)
    {
        return uart_is_readable(uart);
    }

    static bool
    hasChar(UsbCdc)
    {
        // weird Hack that relies on the fact that USB CDC is set up the way it is
        return tud_cdc_available();
    }

    // ----

    static char
    getChar(uart_inst_t* const uart)
    {
        // FIXME: Find out why spurious MSBit is set on every fourth char.
        // Perhaps unintentional FIFO flag? Or "EOF"?
        return uart_getc(uart) & 0x7F;
    }

    static char
    getChar(UsbCdc)
    {
        return stdio_getchar();
    }


    Output mOutput;
    std::array<char, 128> mPrintBuffer;
};