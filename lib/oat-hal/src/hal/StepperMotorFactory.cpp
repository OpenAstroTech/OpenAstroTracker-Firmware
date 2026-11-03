#include "StepperMotorFactory.hpp"

#include "Configuration.hpp"

// The interrupt engines only exist on the AVR core *and* only when the interrupt stepper library
// is selected: `avr/StepperConfiguration.hpp` declares them under `NEW_STEPPER_LIB`. An ATmega2560
// built without it drives the axes through `AccelStepper` like any other board.
#if defined(ARDUINO_AVR_ATmega2560) && defined(NEW_STEPPER_LIB)
    #include "avr/InterruptStepperFactory.hpp"

/// `AccelStepper::DRIVER`, the interface style the engines were always built with. The interrupt
/// engine ignores it beyond `init()`, so it is named once here rather than at every call site.
namespace
{
constexpr uint8_t kDriverInterface = 1;
}
#else
    #include "arduino/AccelStepperMotor.hpp"
#endif

namespace oat
{
namespace hal
{

#if !(defined(ARDUINO_AVR_ATmega2560) && defined(NEW_STEPPER_LIB))
namespace
{
/// One engine per role, in static storage: the mount keeps every axis for the lifetime of the
/// program, so building a fresh engine per call would only allocate. Each role has its own engine
/// because the two RA engines and the two DEC engines run at different microstep resolutions.
IStepperMotor &motorFor(AxisRole role, uint8_t pin1, uint8_t pin2)
{
    switch (role)
    {
        case AxisRole::RaSlew:
        {
            static AccelStepper engine(AccelStepper::DRIVER, pin1, pin2);
            static AccelStepperMotor motor(engine);
            return motor;
        }
        case AxisRole::RaTracking:
        {
            static AccelStepper engine(AccelStepper::DRIVER, pin1, pin2);
            static AccelStepperMotor motor(engine);
            return motor;
        }
        case AxisRole::DecSlew:
        {
            static AccelStepper engine(AccelStepper::DRIVER, pin1, pin2);
            static AccelStepperMotor motor(engine);
            return motor;
        }
        case AxisRole::DecGuide:
        {
            static AccelStepper engine(AccelStepper::DRIVER, pin1, pin2);
            static AccelStepperMotor motor(engine);
            return motor;
        }
    #if (AZ_STEPPER_TYPE != STEPPER_TYPE_NONE)
        case AxisRole::Az:
        {
            static AccelStepper engine(AccelStepper::DRIVER, pin1, pin2);
            static AccelStepperMotor motor(engine);
            return motor;
        }
    #endif
    #if (ALT_STEPPER_TYPE != STEPPER_TYPE_NONE)
        case AxisRole::Alt:
        {
            static AccelStepper engine(AccelStepper::DRIVER, pin1, pin2);
            static AccelStepperMotor motor(engine);
            return motor;
        }
    #endif
    #if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
        case AxisRole::Focus:
        {
            static AccelStepper engine(AccelStepper::DRIVER, pin1, pin2);
            static AccelStepperMotor motor(engine);
            return motor;
        }
    #endif
    }
    static AccelStepper engine(AccelStepper::DRIVER, pin1, pin2);
    static AccelStepperMotor motor(engine);
    return motor;
}
}  // namespace
#endif

IStepperMotor *makeAxisMotor(AxisRole role, uint8_t pin1, uint8_t pin2)
{
#if defined(ARDUINO_AVR_ATmega2560) && defined(NEW_STEPPER_LIB)
    switch (role)
    {
        case AxisRole::RaSlew:
            return avr::makeRaSlewMotor(kDriverInterface, pin1, pin2);
        case AxisRole::RaTracking:
            return avr::makeRaTrkMotor(kDriverInterface, pin1, pin2);
        case AxisRole::DecSlew:
            return avr::makeDecSlewMotor(kDriverInterface, pin1, pin2);
        case AxisRole::DecGuide:
            return avr::makeDecTrkMotor(kDriverInterface, pin1, pin2);
    #if (AZ_STEPPER_TYPE != STEPPER_TYPE_NONE)
        case AxisRole::Az:
            return avr::makeAzSlewMotor(kDriverInterface, pin1, pin2);
    #endif
    #if (ALT_STEPPER_TYPE != STEPPER_TYPE_NONE)
        case AxisRole::Alt:
            return avr::makeAltSlewMotor(kDriverInterface, pin1, pin2);
    #endif
    #if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
        case AxisRole::Focus:
            return avr::makeFocusSlewMotor(kDriverInterface, pin1, pin2);
    #endif
    }
    return nullptr;
#else
    return &motorFor(role, pin1, pin2);
#endif
}

}  // namespace hal
}  // namespace oat
