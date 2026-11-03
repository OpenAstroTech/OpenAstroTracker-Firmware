#pragma once

#include <stddef.h>
#include <stdint.h>

#include "hal/ISerialPort.hpp"
#include "types/RingBuffer.hpp"

namespace oat
{
namespace hal
{

/// `ISerialPort` that drains the port it wraps into a fixed ring buffer.
///
/// A UART backend's own receive FIFO is a hardware detail that differs per chip and is often a
/// handful of bytes deep. Reading it into a buffer of a known size is what makes
/// `available()`/`read()` deterministic for the framing layer above, and it is where the overflow
/// policy lives: bytes are dropped, and counted, instead of the device stalling.
///
/// `pump()` runs on every call that touches the buffer, so a caller that polls `available()`
/// regularly gets the drain for free.
template <size_t Capacity> class RingBufferedSerialPort final : public ISerialPort
{
  public:
    explicit RingBufferedSerialPort(ISerialPort &port) : _port(port)
    {
    }

    int available() override
    {
        pump();
        return static_cast<int>(_buffer.available());
    }

    int read() override
    {
        pump();
        uint8_t value = 0;
        return _buffer.pop(value) ? static_cast<int>(value) : -1;
    }

    int peek() override
    {
        pump();
        uint8_t value = 0;
        return _buffer.peek(value) ? static_cast<int>(value) : -1;
    }

    size_t write(uint8_t value) override
    {
        return _port.write(value);
    }

    size_t write(const uint8_t *data, size_t length) override
    {
        return _port.write(data, length);
    }

    void flush() override
    {
        _port.flush();
    }

    /// Bytes lost because the buffer was full. Diagnostics and tests.
    uint32_t dropped() const
    {
        return _buffer.dropped();
    }

  private:
    /// Moves whatever the port has into the buffer, up to the space the buffer has.
    void pump()
    {
        int waiting = _port.available();
        while (waiting-- > 0 && _buffer.free() > 0)
        {
            const int value = _port.read();
            if (value < 0)
            {
                return;
            }
            _buffer.push(static_cast<uint8_t>(value));
        }
    }

    ISerialPort &_port;
    oat::types::RingBuffer<uint8_t, Capacity> _buffer;
};

}  // namespace hal
}  // namespace oat
