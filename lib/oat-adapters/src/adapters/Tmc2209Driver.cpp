#include "adapters/Tmc2209Driver.hpp"

namespace oat
{
namespace adapters
{

Tmc2209Driver::Tmc2209Driver(oat::hal::ITmcDriver &driver) : _driver(driver)
{
}

bool Tmc2209Driver::testConnection()
{
    return _driver.testConnection();
}

void Tmc2209Driver::begin()
{
    _driver.begin();
}

void Tmc2209Driver::beginSerial(uint32_t baudRate)
{
    _driver.beginSerial(baudRate);
}

void Tmc2209Driver::microsteps(uint16_t value)
{
    _driver.microsteps(value);
}

void Tmc2209Driver::rms_current(uint16_t milliamps)
{
    _driver.rms_current(milliamps);
}

void Tmc2209Driver::rms_current(uint16_t milliamps, float holdMultiplier)
{
    _driver.rms_current(milliamps, holdMultiplier);
}

void Tmc2209Driver::toff(uint8_t value)
{
    _driver.toff(value);
}

void Tmc2209Driver::blank_time(uint8_t value)
{
    _driver.blank_time(value);
}

void Tmc2209Driver::vsense(bool value)
{
    _driver.vsense(value);
}

void Tmc2209Driver::semin(uint8_t value)
{
    _driver.semin(value);
}

void Tmc2209Driver::iholddelay(uint8_t value)
{
    _driver.iholddelay(value);
}

void Tmc2209Driver::TPOWERDOWN(uint8_t value)
{
    _driver.TPOWERDOWN(value);
}

void Tmc2209Driver::TCOOLTHRS(uint32_t value)
{
    _driver.TCOOLTHRS(value);
}

void Tmc2209Driver::SGTHRS(uint8_t value)
{
    _driver.SGTHRS(value);
}

void Tmc2209Driver::en_spreadCycle(bool value)
{
    _driver.en_spreadCycle(value);
}

void Tmc2209Driver::pdn_disable(bool value)
{
    _driver.pdn_disable(value);
}

void Tmc2209Driver::mstep_reg_select(bool value)
{
    _driver.mstep_reg_select(value);
}

void Tmc2209Driver::I_scale_analog(bool value)
{
    _driver.I_scale_analog(value);
}

void Tmc2209Driver::fclktrim(uint8_t value)
{
    _driver.fclktrim(value);
}

void Tmc2209Driver::VACTUAL(int32_t value)
{
    _driver.VACTUAL(value);
}

void Tmc2209Driver::shaft(bool value)
{
    _driver.shaft(value);
}

uint16_t Tmc2209Driver::rms_current()
{
    return _driver.rms_current();
}

uint16_t Tmc2209Driver::cs_actual()
{
    return _driver.cs_actual();
}

bool Tmc2209Driver::vsense()
{
    return _driver.vsense();
}

}  // namespace adapters
}  // namespace oat
