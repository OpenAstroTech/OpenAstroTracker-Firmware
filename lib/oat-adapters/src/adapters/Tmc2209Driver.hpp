#pragma once

#include "hal/ITmcDriver.hpp"
#include "ports/IMotorDriver.hpp"

namespace oat
{
namespace adapters
{

/// `ports::IMotorDriver` over a `hal::ITmcDriver`.
///
/// The transport (a shared `Stream` or the library's own software serial) and the library object
/// itself live in the HAL backend; this class is the one line between the domain's driver port and
/// that capability, so it names no vendor type and never owns anything.
class Tmc2209Driver final : public oat::ports::IMotorDriver
{
  public:
    /// The backend is built by the composition root and lives as long as the mount does.
    explicit Tmc2209Driver(oat::hal::ITmcDriver &driver);

    void begin() override;

    void beginSerial(uint32_t baudRate) override;

    /// Asks the driver to identify itself over UART. True when it answered.
    bool testConnection() override;

    void microsteps(uint16_t value) override;

    void rms_current(uint16_t milliamps) override;

    void rms_current(uint16_t milliamps, float holdMultiplier) override;

    void toff(uint8_t value) override;

    void blank_time(uint8_t value) override;

    void vsense(bool value) override;

    void semin(uint8_t value) override;

    void iholddelay(uint8_t value) override;

    void TPOWERDOWN(uint8_t value) override;

    void TCOOLTHRS(uint32_t value) override;

    void SGTHRS(uint8_t value) override;

    void en_spreadCycle(bool value) override;

    void pdn_disable(bool value) override;

    void mstep_reg_select(bool value) override;

    void I_scale_analog(bool value) override;

    void fclktrim(uint8_t value) override;

    void VACTUAL(int32_t value) override;

    void shaft(bool value) override;

    uint16_t rms_current() override;

    uint16_t cs_actual() override;

    bool vsense() override;

  private:
    oat::hal::ITmcDriver &_driver;
};

}  // namespace adapters
}  // namespace oat
