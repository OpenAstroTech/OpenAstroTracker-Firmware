#pragma once

#include "hal/IGpioPin.hpp"
#include "ports/IHomingSensor.hpp"

namespace oat
{
namespace adapters
{

/// `ports::IHomingSensor` over one GPIO pin.
///
/// Like `GpioEndSwitch`, the wired polarity is an adapter detail: the homing controller only ever
/// asks "does the sensor see the magnet".
class HallHomingSensor final : public oat::ports::IHomingSensor
{
  public:
    HallHomingSensor(oat::hal::IGpioPin &pin, oat::hal::PinLevel activeLevel) : _pin(pin), _activeLevel(activeLevel)
    {
    }

    bool isTriggered() override
    {
        return _pin.read() == _activeLevel;
    }

  private:
    oat::hal::IGpioPin &_pin;
    oat::hal::PinLevel _activeLevel;
};

}  // namespace adapters
}  // namespace oat
