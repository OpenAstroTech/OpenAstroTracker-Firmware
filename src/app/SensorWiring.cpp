#include "SensorWiring.hpp"

#include "BoardWiring.hpp"

#include "ConfigBuilder.hpp"
#include "ports/ILogger.hpp"
#include "EndSwitchMonitor.hpp"
#include "HomingRunner.hpp"
#include "adapters/GpioEndSwitch.hpp"
#include "adapters/HallHomingSensor.hpp"
#include "hal/arduino/ArduinoGpioPin.hpp"

namespace
{
#if (USE_RA_END_SWITCH == 1) || (USE_DEC_END_SWITCH == 1) || (USE_HALL_SENSOR_RA_AUTOHOME == 1) || (USE_HALL_SENSOR_DEC_AUTOHOME == 1)
oat::hal::PinLevel toPinLevel(int activeState)
{
    return (activeState == LOW) ? oat::hal::PinLevel::Low : oat::hal::PinLevel::High;
}
#endif

#if (USE_RA_END_SWITCH == 1) || (USE_DEC_END_SWITCH == 1) || (USE_HALL_SENSOR_RA_AUTOHOME == 1) || (USE_HALL_SENSOR_DEC_AUTOHOME == 1)
/// One input pin as a domain switch. The pin and the adapter live in function-local static
/// storage: the board has a fixed set of them, they live for the lifetime of the program, and the
/// polarity is the adapter's business. `Slot` names which of the board's inputs this is, so each
/// call site gets its own pair.
template <unsigned Slot>
oat::ports::IEndSwitch &makeEndSwitch(uint8_t pin, int activeState)
{
    struct Input
    {
        oat::hal::ArduinoGpioPin gpio;
        oat::adapters::GpioEndSwitch endSwitch;

        Input(uint8_t pin, int activeState) : gpio(pin), endSwitch(gpio, toPinLevel(activeState))
        {
            gpio.configure(oat::hal::PinMode::InputPullup);
        }
    };

    static Input input(pin, activeState);
    return input.endSwitch;
}
#endif

#if (USE_HALL_SENSOR_RA_AUTOHOME == 1) || (USE_HALL_SENSOR_DEC_AUTOHOME == 1)
/// The hall-sensor form of `makeEndSwitch()`, with the same static storage.
template <unsigned Slot>
oat::ports::IHomingSensor &makeHomingSensor(uint8_t pin, int activeState)
{
    struct Input
    {
        oat::hal::ArduinoGpioPin gpio;
        oat::adapters::HallHomingSensor sensor;

        Input(uint8_t pin, int activeState) : gpio(pin), sensor(gpio, toPinLevel(activeState))
        {
            gpio.configure(oat::hal::PinMode::InputPullup);
        }
    };

    static Input input(pin, activeState);
    return input.sensor;
}
#endif

/// One device per sensor role, in static storage: `attachSensors()` runs once at boot and the
/// mount keeps the devices for the lifetime of the program.
template <unsigned Slot>
oat::app::EndSwitchMonitor &makeEndSwitchMonitor(
    oat::app::UiPorts &ports, oat::ports::StepperAxis axis, oat::ports::IEndSwitch &first, oat::ports::IEndSwitch &second)
{
    static oat::app::EndSwitchMonitor monitor(ports, axis, first, second);
    return monitor;
}

template <unsigned Slot>
oat::app::HallSensorHoming &makeHallSensorHoming(
    oat::app::UiPorts &ports, oat::core::MountState &state, oat::ports::StepperAxis axis, oat::ports::IHomingSensor &sensor)
{
    static oat::app::HallSensorHoming homing(ports, state, axis, sensor);
    return homing;
}
}  // namespace

namespace oat
{
namespace app
{

void attachSensors(oat::app::MountExecutor &mount)
{
    oat::app::AxisBank::Sensors sensors;

    const oat::core::SensorConfig config = buildSensorConfig();

#if USE_RA_END_SWITCH == 1
    const int raEndSwitchState = config.raEndSwitchActiveState;
    sensors.raEndSwitch        = &makeEndSwitchMonitor<0>(ui,
                                                   oat::ports::StepperAxis::RA_STEPS,
                                                   makeEndSwitch<0>(RA_ENDSWITCH_EAST_SENSOR_PIN, raEndSwitchState),
                                                   makeEndSwitch<1>(RA_ENDSWITCH_WEST_SENSOR_PIN, raEndSwitchState));
#endif

#if USE_DEC_END_SWITCH == 1
    const int decEndSwitchState = config.decEndSwitchActiveState;
    sensors.decEndSwitch        = &makeEndSwitchMonitor<1>(ui,
                                                    oat::ports::StepperAxis::DEC_STEPS,
                                                    makeEndSwitch<2>(DEC_ENDSWITCH_DOWN_SENSOR_PIN, decEndSwitchState),
                                                    makeEndSwitch<3>(DEC_ENDSWITCH_UP_SENSOR_PIN, decEndSwitchState));
#endif

#if USE_HALL_SENSOR_RA_AUTOHOME == 1
    const int raHomingState = config.raHomingSensorActiveState;
    sensors.raHoming = &makeHallSensorHoming<0>(ui, mountCoordinator.state(), oat::ports::StepperAxis::RA_STEPS, makeHomingSensor<0>(RA_HOMING_SENSOR_PIN, raHomingState));
#endif

#if USE_HALL_SENSOR_DEC_AUTOHOME == 1
    const int decHomingState = config.decHomingSensorActiveState;
    sensors.decHoming        = &makeHallSensorHoming<1>(
        ui, mountCoordinator.state(), oat::ports::StepperAxis::DEC_STEPS, makeHomingSensor<1>(DEC_HOMING_SENSOR_PIN, decHomingState));
#endif

    mount.attachSensors(sensors);
}

void initHomingSensorPins()
{
#if USE_HALL_SENSOR_RA_AUTOHOME == 1
    pinMode(RA_HOMING_SENSOR_PIN, INPUT);
#endif
#if USE_HALL_SENSOR_DEC_AUTOHOME == 1
    pinMode(DEC_HOMING_SENSOR_PIN, INPUT);
#endif
}

}  // namespace app
}  // namespace oat