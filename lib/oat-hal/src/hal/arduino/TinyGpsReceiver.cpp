#include "hal/arduino/TinyGpsReceiver.hpp"

namespace oat
{
namespace hal
{

void TinyGpsReceiver::poll()
{
    while (_port.available() > 0)
    {
        _decoder.encode(static_cast<char>(_port.read()));
    }
}

bool TinyGpsReceiver::hasLocation()
{
    return _decoder.location.isValid();
}

oat::types::GpsFix TinyGpsReceiver::fix()
{
    oat::types::GpsFix result = {};

    result.locationValid = _decoder.location.isValid();
    result.latitude      = _decoder.location.lat();
    result.longitude     = _decoder.location.lng();
    result.locationAgeMs = _decoder.location.age();
    result.dateTimeValid = _decoder.date.isValid() && _decoder.time.isValid();
    result.year          = static_cast<uint16_t>(_decoder.date.year());
    result.month         = static_cast<uint8_t>(_decoder.date.month());
    result.day           = static_cast<uint8_t>(_decoder.date.day());
    result.hour          = static_cast<uint8_t>(_decoder.time.hour());
    result.minute        = static_cast<uint8_t>(_decoder.time.minute());
    result.second        = static_cast<uint8_t>(_decoder.time.second());
    result.satellites    = static_cast<uint8_t>(_decoder.satellites.value());

    return result;
}

}  // namespace hal
}  // namespace oat
