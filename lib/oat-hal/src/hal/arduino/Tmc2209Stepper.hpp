#pragma once

#include <stdint.h>

#include "hal/ITmcDriver.hpp"
#include "hal/WarningGuard.hpp"

PUSH_NO_WARNINGS
#include <TMCStepper.h>
POP_NO_WARNINGS

class Stream;

namespace oat
{
namespace hal
{

/// The `toff` (off-time) the TMC2209 is configured with.
///
/// StealthChop needs `toff >= 3` for its slow-decay phase, but the boards do not agree on the
/// value: the RP2040 boards run 4, every other board 1. That used to be a `#if
/// defined(ARDUINO_ARCH_RP2040)` pair repeated once per driver in `Mount.cpp`; it is one platform
/// fact, so it is stated once here.
#if defined(ARDUINO_ARCH_RP2040)
inline constexpr uint8_t kTmc2209Toff = 4;
#else
inline constexpr uint8_t kTmc2209Toff = 1;
#endif

/// The mounting points a UART TMC2209 can drive. Each one owns its driver object.
enum class Tmc2209Slot : uint8_t
{
    Ra,
    Dec,
    Az,
    Alt,
    Focus,
};

/// `hal::ITmcDriver` over the TMCStepper library's `TMC2209Stepper`, in either UART wiring.
///
/// The library object is a by-value member, so a driver costs exactly what the library costs and
/// there is nothing to allocate or free. The two constructors are the library's two wirings — a
/// shared `Stream` (hardware UART, or a `Stream` the caller already created) and the library's own
/// software serial; the build picks one per board, and the factory below is the only caller.
class Tmc2209Stepper final : public ITmcDriver
{
  public:
    Tmc2209Stepper(Stream *serial, float rsense, uint8_t address);

#if SW_CAPABLE_PLATFORM
    Tmc2209Stepper(uint16_t softwareSerialRxPin, uint16_t softwareSerialTxPin, float rsense, uint8_t address);
#else
    /// Platforms without software serial have no second wiring; the library deletes this
    /// constructor there, and so does this class.
    Tmc2209Stepper(uint16_t, uint16_t, float, uint8_t) = delete;
#endif

    void begin() override;

    void beginSerial(uint32_t baudRate) override;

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
    TMC2209Stepper _driver;
};

/// The driver for one mounting point, in static storage.
///
/// The firmware builds each of its (at most five) UART drivers exactly once, at boot, and keeps
/// them for the lifetime of the program; the template parameter is what gives each slot its own
/// static object, so five axes get five drivers instead of one shared instance.
template <Tmc2209Slot Slot>
ITmcDriver &makeTmc2209Driver(Stream &serial, float rsense, uint8_t address)
{
    static Tmc2209Stepper driver(&serial, rsense, address);
    return driver;
}

#if SW_CAPABLE_PLATFORM
template <Tmc2209Slot Slot>
ITmcDriver &makeTmc2209Driver(uint16_t softwareSerialRxPin, uint16_t softwareSerialTxPin, float rsense, uint8_t address)
{
    static Tmc2209Stepper driver(softwareSerialRxPin, softwareSerialTxPin, rsense, address);
    return driver;
}
#endif

}  // namespace hal
}  // namespace oat
