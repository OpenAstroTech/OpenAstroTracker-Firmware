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

#if (USE_RA_END_SWITCH == 1) || (USE_DEC_END_SWITCH == 1)
/// One input pin as a domain switch. The pin object lives for the lifetime of the program;
/// polarity is the adapter's business.
oat::ports::IEndSwitch &makeEndSwitch(uint8_t pin, int activeState)
{
    oat::hal::ArduinoGpioPin *gpio = new oat::hal::ArduinoGpioPin(pin);
    gpio->configure(oat::hal::PinMode::InputPullup);
    return *new oat::adapters::GpioEndSwitch(*gpio, toPinLevel(activeState));
}
#endif

#if (USE_HALL_SENSOR_RA_AUTOHOME == 1) || (USE_HALL_SENSOR_DEC_AUTOHOME == 1)
oat::ports::IHomingSensor &makeHomingSensor(uint8_t pin, int activeState)
{
    oat::hal::ArduinoGpioPin *gpio = new oat::hal::ArduinoGpioPin(pin);
    gpio->configure(oat::hal::PinMode::InputPullup);
    return *new oat::adapters::HallHomingSensor(*gpio, toPinLevel(activeState));
}
#endif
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
    sensors.raEndSwitch        = new EndSwitchMonitor(ui,
                                               StepperAxis::RA_STEPS,
                                               makeEndSwitch(RA_ENDSWITCH_EAST_SENSOR_PIN, raEndSwitchState),
                                               makeEndSwitch(RA_ENDSWITCH_WEST_SENSOR_PIN, raEndSwitchState));
#endif

#if USE_DEC_END_SWITCH == 1
    const int decEndSwitchState = config.decEndSwitchActiveState;
    sensors.decEndSwitch        = new EndSwitchMonitor(ui,
                                                StepperAxis::DEC_STEPS,
                                                makeEndSwitch(DEC_ENDSWITCH_DOWN_SENSOR_PIN, decEndSwitchState),
                                                makeEndSwitch(DEC_ENDSWITCH_UP_SENSOR_PIN, decEndSwitchState));
#endif

#if USE_HALL_SENSOR_RA_AUTOHOME == 1
    const int raHomingState = config.raHomingSensorActiveState;
    sensors.raHoming
        = new HallSensorHoming(ui, mountCoordinator.state(), StepperAxis::RA_STEPS, makeHomingSensor(RA_HOMING_SENSOR_PIN, raHomingState));
#endif

#if USE_HALL_SENSOR_DEC_AUTOHOME == 1
    const int decHomingState = config.decHomingSensorActiveState;
    sensors.decHoming        = new HallSensorHoming(
        ui, mountCoordinator.state(), StepperAxis::DEC_STEPS, makeHomingSensor(DEC_HOMING_SENSOR_PIN, decHomingState));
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