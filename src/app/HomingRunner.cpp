#include "types/MathUtil.hpp"
#include "HomingRunner.hpp"

#include "Configuration.hpp"
#include "ports/ILogger.hpp"
#include "core/MountState.hpp"
#include "hal/CriticalSection.hpp"
#include "../libs/MappedDict/MappedDict.hpp"

namespace oat
{
namespace app
{

/////////////////////////////////
//
// getHomingState
//
/////////////////////////////////
String HallSensorHoming::getHomingState(oat::core::HomingState state) const
{
    MappedDict<oat::core::HomingState, String>::DictEntry_t lookupTable[] = {
        {oat::core::HomingState::MoveOff, F("MOVE_OFF")},
        {oat::core::HomingState::MovingOff, F("MOVING_OFF")},
        {oat::core::HomingState::StopAtTime, F("STOP_AT_TIME")},
        {oat::core::HomingState::WaitForStop, F("WAIT_FOR_STOP")},
        {oat::core::HomingState::StartFindStart, F("START_FIND_START")},
        {oat::core::HomingState::FindingStart, F("FINDING_START")},
        {oat::core::HomingState::FindingStartReverse, F("FINDING_START_REVERSE")},
        {oat::core::HomingState::FindingEnd, F("FINDING_END")},
        {oat::core::HomingState::RangeFound, F("RANGE_FOUND")},
        {oat::core::HomingState::Failed, F("FAILED")},
        {oat::core::HomingState::Successful, F("SUCCESSFUL")},
        {oat::core::HomingState::NotActive, F("NOT_ACTIVE")},
    };

    auto strLookup = MappedDict<oat::core::HomingState, String>(lookupTable, oat::types::arraySize(lookupTable));
    String rtnStr;
    if (strLookup.tryGet(state, &rtnStr))
    {
        return rtnStr;
    }
    return F("WTF_STATE");
}

/////////////////////////////////
//
// getHomingState
//
/////////////////////////////////
oat::core::HomingState HallSensorHoming::getHomingState() const
{
    return _controller.state();
}

/////////////////////////////////
//
// getLastResult
//
/////////////////////////////////
oat::core::HomingResult HallSensorHoming::homingResult() const
{
    return _controller.result();
}

String HallSensorHoming::getLastResult() const
{
    MappedDict<oat::core::HomingResult, String>::DictEntry_t lookupTable[] = {
        {oat::core::HomingResult::Succeeded, F("SUCCEEDED")},
        {oat::core::HomingResult::NeverRun, F("NEVER RUN")},
        {oat::core::HomingResult::InProgress, F("IN PROGRESS")},
        {oat::core::HomingResult::CantMoveOffSensor, F("CANT MOVE OFF SENSOR")},
        {oat::core::HomingResult::CantFindSensorOnReverse, F("CANT FIND SENSOR ON REVERSE")},
        {oat::core::HomingResult::CantFindSensorEnd, F("CANT FIND SENSOR END")},
    };

    auto strLookup = MappedDict<oat::core::HomingResult, String>(lookupTable, oat::types::arraySize(lookupTable));
    String rtnStr;
    if (strLookup.tryGet(_controller.result(), &rtnStr))
    {
        return rtnStr;
    }
    return F("WTF_STATE");
}

/////////////////////////////////
//
// CTOR
//
/////////////////////////////////
HallSensorHoming::HallSensorHoming(oat::app::UiPorts &ports, oat::core::MountState &state, oat::ports::StepperAxis axis, oat::ports::IHomingSensor &sensor)
    : _ui(ports), _state(state), _axis(axis), _sensor(sensor), _savedRate(0), _wasTracking(ports.motion->isSlewingTRK())
{
    // `_wasTracking` is re-read at the start of every run; see findHomeByHallSensor(), because one
    // instance now serves every homing attempt instead of one per attempt.
}

/////////////////////////////////
//
// setStatus / clearStatus
//
/////////////////////////////////
void HallSensorHoming::setStatus(uint16_t bits)
{
    const oat::hal::CriticalSection lock;
    _state.set(bits);
}

void HallSensorHoming::clearStatus(uint16_t bits)
{
    const oat::hal::CriticalSection lock;
    _state.clear(bits);
}

/////////////////////////////////
//
// findHomeByHallSensor
//
/////////////////////////////////
bool HallSensorHoming::findHomeByHallSensor(int initialDirection, int searchDistance)
{
    const long stepsPerDegree = (long) _ui.config->getStepsPerDegree(_axis);
    _savedRate                = (uint8_t) _ui.config->getSlewRate();
    // Whether tracking was on when the run began decides whether it is restarted afterwards. The
    // object used to be rebuilt per attempt, so this was captured in the constructor; capture it
    // per run now that a single instance is reused.
    _wasTracking = _ui.motion->isSlewingTRK();
    _controller.start(initialDirection,
                      searchDistance,
                      stepsPerDegree,
                      _ui.read->getCurrentStepperPosition(_axis),
                      _ui.config->getHomingOffset(_axis),
                      sensorIsActive());

    _ui.config->setSlewRate(4);
    setStatus(STATUS_FINDING_HOME);

    LOG(DEBUG_STEPPERS,
        "[HOMING]: Start homing procedure. Axis %d, StepsPerDegree: %l, SearchDist: %d",
        (int) _axis,
        stepsPerDegree,
        searchDistance);
    if (sensorIsActive())
    {
        LOG(DEBUG_STEPPERS, "[HOMING]: Sensor is signalled, starting in %s", getHomingState(_controller.state()).c_str());
    }
    else
    {
        LOG(DEBUG_STEPPERS, "[HOMING]: Sensor is not signalled, starting in %s", getHomingState(_controller.state()).c_str());
    }

    return true;
}

/////////////////////////////////
//
// processHomingProgress
//
/////////////////////////////////
void HallSensorHoming::processHomingProgress()
{
    const oat::core::HomingState previous = _controller.state();
    const oat::core::HomingStep step      = _controller.update(
        sensorIsActive(), _ui.read->isAxisRunning(_axis), _ui.read->getCurrentStepperPosition(_axis), _ui.clock->now());

    logTransition(previous, step);

    switch (step.action)
    {
        case oat::core::HomingAction::None:
            break;

        case oat::core::HomingAction::MoveBy:
            _ui.motion->moveStepperBy(_axis, step.steps);
            break;

        case oat::core::HomingAction::StopAxis:
            _ui.motion->stopSlewing(_axis);
            break;

        case oat::core::HomingAction::Succeeded:
            _ui.motion->setHome(false);
            _ui.config->setSlewRate(_savedRate);
            clearStatus(STATUS_FINDING_HOME);
            if (_wasTracking)
            {
                _ui.motion->startSlewing(TRACKING);
            }
            break;

        case oat::core::HomingAction::Failed:
            _ui.config->setSlewRate(_savedRate);
            clearStatus(STATUS_FINDING_HOME);
            setStatus(STATUS_SLEWING | STATUS_SLEWING_TO_TARGET);
            _ui.motion->moveStepperTo(_axis, _controller.startPosition());
            break;
    }
}

/////////////////////////////////
//
// isIdleOrComplete
//
/////////////////////////////////
bool HallSensorHoming::isIdleOrComplete() const
{
    return !_controller.isActive();
}

bool HallSensorHoming::sensorIsActive() const
{
    return _sensor.isTriggered();
}

/// One line per state change, carrying the action that change produced. The state names
/// and the move distances are the ones the previous per-state logging printed.
void HallSensorHoming::logTransition(oat::core::HomingState previous, const oat::core::HomingStep &step)
{
    const oat::core::HomingState current = _controller.state();
    if (current == previous)
    {
        return;
    }

    LOG(DEBUG_STEPPERS, "[HOMING]: %s -> %s", getHomingState(previous).c_str(), getHomingState(current).c_str());

    switch (step.action)
    {
        case oat::core::HomingAction::MoveBy:
            LOG(DEBUG_STEPPERS, "[HOMING]: moving by %l steps", step.steps);
            break;
        case oat::core::HomingAction::StopAxis:
            LOG(DEBUG_STEPPERS, "[HOMING]: stopping axis");
            break;
        case oat::core::HomingAction::Succeeded:
            LOG(DEBUG_STEPPERS,
                "[HOMING]: homed, sensor range [%l, %l]",
                _controller.sensorStartPosition(),
                _controller.sensorEndPosition());
            break;
        case oat::core::HomingAction::Failed:
            LOG(DEBUG_STEPPERS, "[HOMING]: failed (%s), returning to %l", getLastResult().c_str(), _controller.startPosition());
            break;
        case oat::core::HomingAction::None:
            break;
    }
}

}  // namespace app
}  // namespace oat
