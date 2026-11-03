#pragma once

#include <stdint.h>

#include "hal/WarningGuard.hpp"

// `StepperConfiguration.hpp` names the vendored engine types (`config::Ra::stepper_slew`, …),
// which are the only place the AVR interrupt-stepper engines are known. They stay private to this
// directory: the functions below return `IStepperMotor *`, so no caller above `hal/` ever names an
// AVR engine type.
PUSH_NO_WARNINGS
#include "StepperConfiguration.hpp"
POP_NO_WARNINGS

#include "InterruptStepperMotor.hpp"

namespace oat
{
namespace hal
{
namespace avr
{

/// Builds one engine for one mounting point.
///
/// The engine and its `IStepperMotor` wrapper live in function-local static storage: they are
/// constructed with the call's arguments the first time the axis is asked for and never freed.
/// The alternative — returning fresh objects — would allocate on the heap at boot, and the mount
/// keeps every axis for the lifetime of the program anyway.
///
/// The interrupt engine's constructor ignores the interface/pin arguments beyond `init()`, so they
/// are kept for symmetry with `hal::AccelStepperMotor`.
inline IStepperMotor *makeRaSlewMotor(uint8_t interfaceType, uint8_t pin1, uint8_t pin2)
{
    using Engine = InterruptAccelStepper<config::Ra::stepper_slew>;
    static Engine engine(interfaceType, pin1, pin2);
    static InterruptStepperMotor<Engine> motor(engine);
    return &motor;
}

inline IStepperMotor *makeRaTrkMotor(uint8_t interfaceType, uint8_t pin1, uint8_t pin2)
{
    using Engine = InterruptAccelStepper<config::Ra::stepper_trk>;
    static Engine engine(interfaceType, pin1, pin2);
    static InterruptStepperMotor<Engine> motor(engine);
    return &motor;
}

inline IStepperMotor *makeDecSlewMotor(uint8_t interfaceType, uint8_t pin1, uint8_t pin2)
{
    using Engine = InterruptAccelStepper<config::Dec::stepper_slew>;
    static Engine engine(interfaceType, pin1, pin2);
    static InterruptStepperMotor<Engine> motor(engine);
    return &motor;
}

inline IStepperMotor *makeDecTrkMotor(uint8_t interfaceType, uint8_t pin1, uint8_t pin2)
{
    using Engine = InterruptAccelStepper<config::Dec::stepper_trk>;
    static Engine engine(interfaceType, pin1, pin2);
    static InterruptStepperMotor<Engine> motor(engine);
    return &motor;
}

#if AZ_STEPPER_TYPE != STEPPER_TYPE_NONE
inline IStepperMotor *makeAzSlewMotor(uint8_t interfaceType, uint8_t pin1, uint8_t pin2)
{
    using Engine = InterruptAccelStepper<config::Az::stepper_slew>;
    static Engine engine(interfaceType, pin1, pin2);
    static InterruptStepperMotor<Engine> motor(engine);
    return &motor;
}
#endif

#if ALT_STEPPER_TYPE != STEPPER_TYPE_NONE
inline IStepperMotor *makeAltSlewMotor(uint8_t interfaceType, uint8_t pin1, uint8_t pin2)
{
    using Engine = InterruptAccelStepper<config::Alt::stepper_slew>;
    static Engine engine(interfaceType, pin1, pin2);
    static InterruptStepperMotor<Engine> motor(engine);
    return &motor;
}
#endif

#if FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE
inline IStepperMotor *makeFocusSlewMotor(uint8_t interfaceType, uint8_t pin1, uint8_t pin2)
{
    using Engine = InterruptAccelStepper<config::Focus::stepper_slew>;
    static Engine engine(interfaceType, pin1, pin2);
    static InterruptStepperMotor<Engine> motor(engine);
    return &motor;
}
#endif

}  // namespace avr
}  // namespace hal
}  // namespace oat
