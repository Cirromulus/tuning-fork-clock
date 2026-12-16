#pragma once

#include <hardware/uart.h>
#include <pico/stdio.h>
#include <tusb.h>

#include <optional>
#include <array>
#include <cstdio>
#include <variant>

// TODO: This could totally be a custom ostream with the c++23 spanstream as an intermediate!


class Serial
{
public:
    Serial() = default;
    Serial(Serial&) = delete;
    Serial operator=(Serial) = delete;


    virtual void
    print(const char c) const = 0;

    virtual void
    print(const char* data) const = 0;

    template<class...Args>
    void
    print(const char* format, Args&&...args) const
    {
        const auto maybeString = string(format, std::forward<Args>(args)...);
        print(maybeString.value_or("-- string too big error --"));
    }

    virtual bool
    hasChar() const = 0;

    virtual char
    getChar() const = 0;

private:
    template<class...Args>
    std::optional<const char*>
    string(const char* format, Args&&...args) const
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

    mutable std::array<char, 128> mPrintBuffer;
};

class UsbSerial : public Serial
{
public:
    void
    print(const char c) const override
    {
        stdio_putchar(c);
    }

    void
    print(const char* buf) const override
    {
        int len = (int)strlen(buf);
        stdio_put_string(buf, len, false, false);
        stdio_flush();
    }

    bool
    hasChar() const override
    {
        // weird Hack that relies on the fact that USB CDC is set up the way it is
        return tud_cdc_available();
    }

    char
    getChar() const override
    {
        return stdio_getchar();
    }
};

class Uart : public Serial
{
public:
    Uart(uart_inst_t* uart) : mUart(uart)
    {
    }

    void
    print(const char c) const override
    {
        uart_putc(mUart, c);
    }

    void
    print(const char* buf) const override
    {
        uart_puts(mUart, buf);
    }

    bool
    hasChar() const override
    {
        return uart_is_readable(mUart);
    }

    char
    getChar() const override
    {
        // FIXME: Find out why spurious MSBit is set on every fourth char.
        // Perhaps unintentional FIFO flag? Or "EOF"?
        return uart_getc(mUart) & 0x7F;
    }
private:
    uart_inst_t* mUart;
};
