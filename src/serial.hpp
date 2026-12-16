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
struct UartIoStream : public UartIStream<readBufSize>, public UartOStream<writeBufSize>
{
    UartIoStream(uart_inst_t* uart) : UartIStream<readBufSize>{uart}, UartOStream<writeBufSize>{uart}
    {}
};

// ----- USB Serial

// Special implementation that should be non-blocking
template<std::size_t N>
class UsbSerialInputStreamBuf : public std::streambuf
{
    std::array<char, N> mBuffer{};

protected:
    int_type underflow() override
    {
        // Already buffered characters?
        if (gptr() < egptr())
            return traits_type::to_int_type(*gptr());

        // Read currently available USB CDC data.
        const auto available = tud_cdc_available();

        if (available == 0)
            return traits_type::eof();

        const auto count = tud_cdc_read(
            mBuffer.data(),
            std::min<std::size_t>(available, N)
        );

        if (count == 0)
            return traits_type::eof();

        setg(mBuffer.data(), mBuffer.data(), mBuffer.data() + count);

        return traits_type::to_int_type(*gptr());
    }

public:
    UsbSerialInputStreamBuf()
    {
        setg(mBuffer.data(), mBuffer.data(), mBuffer.data());
    }
};

template<std::size_t N>
class UsbSerialIstream : public std::istream
{
    UsbSerialInputStreamBuf<N> mBuffer;

public:
    UsbSerialIstream()
        : std::istream(nullptr)
    {
        rdbuf(&mBuffer);
    }
};
