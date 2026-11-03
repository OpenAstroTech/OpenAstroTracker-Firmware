#pragma once

#include <stdint.h>

namespace oat
{
namespace hal
{

/// Register-level access to a TMC stepper driver (UART variants).
///
/// Names mirror the TMCStepper library so `adapters::Tmc2209Driver` stays a
/// translation layer and never names a library type. The surface is what `Mount` configures today; register access is
/// write-mostly and the handful of readable fields are the getters at the bottom.
class ITmcDriver
{
  public:
    virtual ~ITmcDriver()
    {
    }

    /// Opens the UART link to the driver (the `begin()` that must precede
    /// `beginSerial` is the pin/register initialisation).
    virtual void begin() = 0;

    virtual void beginSerial(uint32_t baudRate) = 0;

    /// Asks the driver to identify itself over UART. True when it answered.
    virtual bool testConnection() = 0;

    // --- current and chopper configuration ---------------------------------

    virtual void microsteps(uint16_t value) = 0;

    virtual void rms_current(uint16_t milliamps) = 0;

    virtual void rms_current(uint16_t milliamps, float holdMultiplier) = 0;

    virtual void toff(uint8_t value) = 0;

    virtual void blank_time(uint8_t value) = 0;

    virtual void vsense(bool value) = 0;

    virtual void semin(uint8_t value) = 0;

    virtual void iholddelay(uint8_t value) = 0;

    virtual void TPOWERDOWN(uint8_t value) = 0;

    // --- stall guard and stealth chop --------------------------------------

    virtual void TCOOLTHRS(uint32_t value) = 0;

    virtual void SGTHRS(uint8_t value) = 0;

    virtual void en_spreadCycle(bool value) = 0;

    // --- driver configuration ---------------------------------------------

    virtual void pdn_disable(bool value) = 0;

    virtual void mstep_reg_select(bool value) = 0;

    virtual void I_scale_analog(bool value) = 0;

    virtual void fclktrim(uint8_t value) = 0;

    // --- motion and shaft ---------------------------------------------------

    /// Raw velocity mode: drives the shaft at a fixed rate with no step pulses from the MCU.
    virtual void VACTUAL(int32_t value) = 0;

    /// Selects which coil pair the self-test velocity drives.
    virtual void shaft(bool value) = 0;

    // --- read-back ---------------------------------------------------------

    virtual uint16_t rms_current() = 0;

    virtual uint16_t cs_actual() = 0;

    virtual bool vsense() = 0;
};

}  // namespace hal
}  // namespace oat
