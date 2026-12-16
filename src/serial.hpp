#pragma once

#include <hardware/uart.h>
#include <pico/stdio.h>
#include <tusb.h>

#include <spanstream>
#include <streambuf>
#include <array>
#include <ostream>
#include <istream>
// #include <utility>

template<std::size_t N>
class UartOStream : public std::ostream
{
    std::array<char, N> mBuffer{};
    std::ospanstream mStream{mBuffer};
    uart_inst_t* mUart;

public:
    UartOStream(uart_inst_t* uart) : mUart(uart)
    {}

    template<typename T>
    UartOStream& operator<<(T&& value)
    {
        mStream << std::forward<T>(value);
        apply();
        return *this;
    }

    // Small optimization to not have to copy raw strings
    UartOStream& operator<<(const char* str)
    {
        while (*str)
            uart_putc(mUart, *str++);
        return *this;
    }

    // std::ostream manipulators: std::endl, std::flush, etc.
    UartOStream& operator<<(std::ostream& (*manip)(std::ostream&))
    {
        manip(mStream);
        return *this;
    }

    // std::ios_base manipulators: std::hex, std::fixed, etc.
    UartOStream& operator<<(std::ios_base& (*manip)(std::ios_base&))
    {
        manip(mStream);
        return *this;
    }

    // std::ios manipulators
    UartOStream& operator<<(std::ios& (*manip)(std::ios&))
    {
        manip(mStream);
        return *this;
    }

private:
    void
    apply()
    {
        const auto written = mStream.rdbuf();
        
        for (const char& c : written)
        {
            uart_putc(mUart, c);
        }
        
        mStream.rdbuf()->pubseekpos(0, std::ios_base::out);
        mStream.clear();
    }
};



template<std::size_t N>
class UartIStreamBuf : public std::streambuf
{
    std::array<char, N> mBuffer{};
    uart_inst_t* mUart;

protected:
    int_type underflow() override
    {
        if (gptr() < egptr())
            return traits_type::to_int_type(*gptr());

        std::size_t i = 0;

        while (i < mBuffer.size() && uart_is_readable(mUart))
            mBuffer[i++] = static_cast<char>(uart_getc(mUart));

        if (i == 0)
            return traits_type::eof();

        setg(mBuffer.data(), mBuffer.data(), mBuffer.data() + i);

        return traits_type::to_int_type(*gptr());
    }

public:
    UartIStreamBuf(uart_inst_t* uart) : mUart(uart)
    {
        setg(mBuffer.data(), mBuffer.data(), mBuffer.data());
    }
};


// Wrapper to "be" a istream
template<std::size_t N>
class UartIStream : public std::istream
{
    UartIStreamBuf<N> mBuffer;

public:
    explicit UartIStream(uart_inst_t* uart)
        : std::istream(nullptr),
          mBuffer(uart)
    {
        rdbuf(&mBuffer);
    }
};


template <std::size_t readBufSize, std::size_t writeBufSize>
struct UartIoStream : public std::iostream, public UartIStream<readBufSize>, public UartOStream<writeBufSize>
{
    UartIoStream(uart_inst_t* uart) : UartIStream<readBufSize>{uart}, UartOStream<writeBufSize>{uart}
    {}
};

// class UsbSerial : public Serial
// {
// public:
//     void
//     print(const char c) const override
//     {
//         stdio_putchar(c);
//     }

//     void
//     print(const char* buf) const override
//     {
//         int len = (int)strlen(buf);
//         stdio_put_string(buf, len, false, false);
//         stdio_flush();
//     }

//     bool
//     hasChar() const override
//     {
//         // weird Hack that relies on the fact that USB CDC is set up the way it is
//         return tud_cdc_available();
//     }

//     char
//     getChar() const override
//     {
//         return stdio_getchar();
//     }
// };

// class Uart : public Serial
// {
// public:
//     Uart(uart_inst_t* uart) : mUart(uart)
//     {
//     }

//     void
//     print(const char c) const override
//     {
//         uart_putc(mUart, c);
//     }

//     void
//     print(const char* buf) const override
//     {
//         uart_puts(mUart, buf);
//     }

//     bool
//     hasChar() const override
//     {
//         return uart_is_readable(mUart);
//     }

//     char
//     getChar() const override
//     {
//         // FIXME: Find out why spurious MSBit is set on every fourth char.
//         // Perhaps unintentional FIFO flag? Or "EOF"?
//         return uart_getc(mUart) & 0x7F;
//     }
// private:
//     uart_inst_t* mUart;
// };
