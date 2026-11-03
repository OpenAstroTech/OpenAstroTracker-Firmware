#include "MountExecutor.hpp"

#include "ConfigBuilder.hpp"
#include "ports/ILogger.hpp"

namespace oat
{
namespace app
{

void MountExecutor::getAZALTPositions(long &azPos, long &altPos)
{
    azPos  = kHasAzStepper ? _axes.az()->currentPosition() : 0;
    altPos = kHasAltStepper ? _axes.alt()->currentPosition() : 0;
}

void MountExecutor::moveAZALTToHome()
{
    if (kHasAzStepper)
    {
        enableAzMotor();
        _axes.az()->moveTo(0);
    }
    if (kHasAltStepper)
    {
        enableAltMotor();
        _axes.alt()->moveTo(0);
    }
}

void MountExecutor::setAZALTHome()
{
    if (kHasAzStepper)
    {
        _axes.az()->setCurrentPosition(0);
        _deps.settings->storeAZPosition(0);
    }
    if (kHasAltStepper)
    {
        _axes.alt()->setCurrentPosition(0);
        _deps.settings->storeALTPosition(0);
    }
}

/////////////////////////////////
void MountExecutor::park()
{
    stopGuiding();
    stopSlewing(ALL_DIRECTIONS | TRACKING);
    waitUntilStopped(ALL_DIRECTIONS);
    _coordinator.parking().beginHoming();
    startSlewingToHome();
    applyParkingStatus();
    publishEvent(oat::types::MountEventType::ParkingStarted);
}

/////////////////////////////////
void MountExecutor::moveBy(int direction, float arcMinutes)
{
    const oat::core::AxisMechanicsConfig mechanics = buildAxisMechanicsConfig();

    if (kHasAzStepper && direction == oat::ports::AZIMUTH_STEPS)
    {
        enableAzMotor();
        long stepsToMove = arcMinutes * mechanics.azimuthStepsPerArcMinute;
        _axes.az()->move(stepsToMove);
    }
    if (kHasAltStepper && direction == oat::ports::ALTITUDE_STEPS)
    {
        enableAltMotor();
        long stepsToMove = arcMinutes * mechanics.altitudeStepsPerArcMinute;
        _axes.alt()->move(stepsToMove);
    }
}

/////////////////////////////////
void MountExecutor::disableAzAltMotors()
{
    if (kHasAzStepper)
    {
        _axes.az()->stop();
    }
    if (kHasAltStepper)
    {
        _axes.alt()->stop();
    }

    if (kHasAzStepper)
    {
        while (_axes.az()->isRunning())
        {
            loop();
        }
    }

    if (kHasAltStepper)
    {
        while (_axes.alt()->isRunning())
        {
            loop();
        }
    }

    if (!buildDriverConfig().azAlwaysOn && kHasAzStepper)
    {
        _deps.azEnablePin->write(oat::hal::PinLevel::High);  // Logic HIGH to disable driver
    }

    if (!buildDriverConfig().altAlwaysOn && kHasAltStepper)
    {
        _deps.altEnablePin->write(oat::hal::PinLevel::High);  // Logic HIGH to disable driver
    }
}

/////////////////////////////////
void MountExecutor::enableAzMotor()
{
    if (!kHasAzStepper)
    {
        return;
    }
    _deps.azEnablePin->write(oat::hal::PinLevel::Low);  // Logic LOW to enable driver
    // Let loop() disable the driver again, even if the move turns out to be zero steps
    // (e.g. move to home while already at home), so it never stays powered.
    _coordinator.azAlt().update(true);
}

void MountExecutor::enableAltMotor()
{
    if (!kHasAltStepper)
    {
        return;
    }
    _deps.altEnablePin->write(oat::hal::PinLevel::Low);  // Logic LOW to enable driver
    // See enableAzMotor()
    _coordinator.azAlt().update(true);
}

/////////////////////////////////
bool MountExecutor::isRunningFocus() const
{
    return _coordinator.focus().isRunning();
}

float MountExecutor::getFocusSpeed() const
{
    return _coordinator.focus().speed();
}

/////////////////////////////////
void MountExecutor::focusSetSpeedByRate(int rate)
{
    _coordinator.focus().setRate(rate, _axes.limits().focusSpeed);
    OAT_LOG(_deps.logger,
            DEBUG_FOCUS,
            "[FOCUS]: focusSetSpeedByRate: rate is %d, factor %f, maxspeed %f -> %f",
            _coordinator.focus().rate(),
            _coordinator.focus().rateFactor(),
            _axes.limits().focusSpeed,
            _coordinator.focus().maxRateSpeed());

    if (_coordinator.focus().isRunning())
    {
        OAT_LOG(_deps.logger, DEBUG_FOCUS, "[FOCUS]: focusSetSpeedByRate: stepper is already running so should adjust speed?");
    }
}

/////////////////////////////////
void MountExecutor::focusContinuousMove(FocuserDirection direction)
{
    // maxSpeed is set to what the rate dictates
    OAT_LOG(_deps.logger,
            DEBUG_FOCUS,
            "[FOCUS]: focusContinuousMove: direction is %d, maxspeed %f",
            direction,
            _coordinator.focus().maxRateSpeed());
    setSpeed(oat::ports::FOCUS_STEPS, static_cast<int>(direction) * _coordinator.focus().maxRateSpeed());
}

/////////////////////////////////
void MountExecutor::focusMoveBy(long steps)
{
    OAT_LOG(_deps.logger,
            DEBUG_FOCUS,
            "[FOCUS]: focusMoveBy: move by %ld steps to %ld. Target Mode.",
            steps,
            _coordinator.focus().position() + steps);
    enableFocusMotor();
    _coordinator.focus().moveBy(steps);
    publishEvent(oat::types::MountEventType::FocusMoving);
}

/////////////////////////////////
long MountExecutor::focusGetStepperPosition()
{
    return _coordinator.focus().position();
}

/////////////////////////////////
void MountExecutor::focusSetStepperPosition(long steps)
{
    _coordinator.focus().setPosition(steps);
}

/////////////////////////////////
void MountExecutor::disableFocusMotor()
{
    OAT_LOG(_deps.logger, DEBUG_FOCUS, "[FOCUS]: disableFocusMotor: stopping motor and waiting.");
    _axes.focus()->stop();
    waitUntilStopped(FOCUSING);

    if (!buildDriverConfig().focusAlwaysOn && kHasFocusStepper)
    {
        _deps.focusEnablePin->write(oat::hal::PinLevel::High);  // Logic HIGH to disable driver
    }
}

/////////////////////////////////
void MountExecutor::enableFocusMotor()
{
    OAT_LOG(_deps.logger, DEBUG_FOCUS, "[FOCUS]: enableFocusMotor: enabling driver pin.");
    _deps.focusEnablePin->write(oat::hal::PinLevel::Low);  // Logic LOW to enable driver
}

/////////////////////////////////
void MountExecutor::focusStop()
{
    OAT_LOG(_deps.logger, DEBUG_FOCUS, "[FOCUS]: focusStop: stopping motor.");
    _coordinator.focus().stop();
}

}  // namespace app
}  // namespace oat
