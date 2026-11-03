#include "hal/arduino/Tmc2209Stepper.hpp"

namespace oat
{
namespace hal
{

Tmc2209Stepper::Tmc2209Stepper(Stream *serial, float rsense, uint8_t address) : _driver(serial, rsense, address)
{
}

#if SW_CAPABLE_PLATFORM
Tmc2209Stepper::Tmc2209Stepper(uint16_t softwareSerialRxPin, uint16_t softwareSerialTxPin, float rsense, uint8_t address)
    : _driver(softwareSerialRxPin, softwareSerialTxPin, rsense, address)
{
}
#endif

bool Tmc2209Stepper::testConnection()
{
    return _driver.test_connection() == 0;
}

void Tmc2209Stepper::beginSerial(uint32_t baudRate)
{
#if SW_CAPABLE_PLATFORM
    _driver.beginSerial(baudRate);
#else
    (void) baudRate;  // the library has no software serial on this platform
#endif
}

void Tmc2209Stepper::begin()
{
    _driver.begin();
}


void Tmc2209Stepper::microsteps(uint16_t value)
{
    _driver.microsteps(value);
}

void Tmc2209Stepper::rms_current(uint16_t milliamps)
{
    _driver.rms_current(milliamps);
}

void Tmc2209Stepper::rms_current(uint16_t milliamps, float holdMultiplier)
{
    _driver.rms_current(milliamps, holdMultiplier);
}

void Tmc2209Stepper::toff(uint8_t value)
{
    _driver.toff(value);
}

void Tmc2209Stepper::blank_time(uint8_t value)
{
    _driver.blank_time(value);
}

void Tmc2209Stepper::vsense(bool value)
{
    _driver.vsense(value);
}

void Tmc2209Stepper::semin(uint8_t value)
{
    _driver.semin(value);
}

void Tmc2209Stepper::iholddelay(uint8_t value)
{
    _driver.iholddelay(value);
}

void Tmc2209Stepper::TPOWERDOWN(uint8_t value)
{
    _driver.TPOWERDOWN(value);
}

void Tmc2209Stepper::TCOOLTHRS(uint32_t value)
{
    _driver.TCOOLTHRS(value);
}

void Tmc2209Stepper::SGTHRS(uint8_t value)
{
    _driver.SGTHRS(value);
}

void Tmc2209Stepper::en_spreadCycle(bool value)
{
    _driver.en_spreadCycle(value);
}

void Tmc2209Stepper::pdn_disable(bool value)
{
    _driver.pdn_disable(value);
}

void Tmc2209Stepper::mstep_reg_select(bool value)
{
    _driver.mstep_reg_select(value);
}

void Tmc2209Stepper::I_scale_analog(bool value)
{
    _driver.I_scale_analog(value);
}

void Tmc2209Stepper::fclktrim(uint8_t value)
{
    _driver.fclktrim(value);
}

void Tmc2209Stepper::VACTUAL(int32_t value)
{
    _driver.VACTUAL(value);
}

void Tmc2209Stepper::shaft(bool value)
{
    _driver.shaft(value);
}

uint16_t Tmc2209Stepper::rms_current()
{
    return _driver.rms_current();
}

uint16_t Tmc2209Stepper::cs_actual()
{
    return _driver.cs_actual();
}

bool Tmc2209Stepper::vsense()
{
    return _driver.vsense();
}

}  // namespace hal
}  // namespace oat
