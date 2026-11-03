#pragma once

#include "hal/IGnssReceiver.hpp"
#include "hal/ISerialPort.hpp"
#include "hal/WarningGuard.hpp"

PUSH_NO_WARNINGS
#include <TinyGPSPlus.h>
POP_NO_WARNINGS

namespace oat
{
namespace hal
{

/// `IGnssReceiver` over a `TinyGPSPlus` decoder reading from an `ISerialPort`.
///
/// The decoder is a by-value member: the firmware builds this object once, at boot, into static
/// storage, and it lives for the lifetime of the program, so there is nothing to allocate and
/// nothing to free. The port's owner opens it (baud rate, pins); this class only moves bytes.
class TinyGpsReceiver final : public IGnssReceiver
{
  public:
    explicit TinyGpsReceiver(ISerialPort &port) : _port(port)
    {
    }

    void poll() override;

    bool hasLocation() override;

    oat::types::GpsFix fix() override;

  private:
    ISerialPort &_port;
    TinyGPSPlus _decoder;
};

}  // namespace hal
}  // namespace oat
