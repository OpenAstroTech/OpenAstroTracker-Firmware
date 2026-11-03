#include "EndSwitchMonitor.hpp"

#include "Configuration.hpp"
#include "ConfigBuilder.hpp"
#include "ports/ILogger.hpp"

#if DEBUG_LEVEL != 0
namespace
{

/// Debug-only: the axis name as it appears in the log lines below.
const char *axisName(oat::ports::StepperAxis axis)
{
    return (axis == oat::ports::StepperAxis::RA_STEPS) ? "RA" : "DEC";
}

}  // namespace
#endif

namespace oat
{
namespace app
{

EndSwitchMonitor::EndSwitchMonitor(UiPorts &ports, oat::ports::StepperAxis axis, oat::ports::IEndSwitch &minSwitch, oat::ports::IEndSwitch &maxSwitch)
    : _ui(ports), _axis(axis), _dir((axis == oat::ports::StepperAxis::RA_STEPS) ? (EAST | WEST) : (NORTH | SOUTH)), _posWhenTriggered(0),
      _state(oat::core::LimitState::NotActive), _minSwitch(minSwitch), _maxSwitch(maxSwitch)
{
}

/////////////////////////////////
//
// processEndSwitchState
//
// This function runs in the interrupt of the stepping code
// so it needs to be very fast. It samples the two switches and lets the
// core state machine say what that means.
//
/////////////////////////////////
void EndSwitchMonitor::processEndSwitchState()
{
    const oat::core::LimitPoll poll {_minSwitch.isTriggered(), _maxSwitch.isTriggered()};
    const oat::core::LimitEvent event = oat::core::pollLimit(_state, poll);

    if ((event == oat::core::LimitEvent::MinimumReached) || (event == oat::core::LimitEvent::MaximumReached))
    {
        // The one side effect the ISR half owns: where the axis was when the switch fired, which
        // the main loop needs to back off by.
        _posWhenTriggered = _ui.read->getCurrentStepperPosition(_dir);
    }

    logEvent(event);
}

/////////////////////////////////
//
// checkSwitchState
//
// This runs in the main loop, next to the mount's tick, where stopping a slew and
// moving off the switch is allowed.
//
/////////////////////////////////
void EndSwitchMonitor::checkSwitchState()
{
    const oat::core::LimitAction action = oat::core::checkLimit(_state, _ui.motion->isSlewingRAorDEC(), _ui.motion->isSlewingTRK());

    switch (action)
    {
        case oat::core::LimitAction::StopSlew:
            {
                int stopSlewDir = _dir;
                // Tracking is stopped as well when RA runs into its maximum.
                if ((_state == oat::core::LimitState::AtMaximum) && (_axis == oat::ports::StepperAxis::RA_STEPS))
                {
                    stopSlewDir |= TRACKING;
                }

                // Set the state first: waitUntilStopped() calls back into this method.
                const bool atMinimum = (_state == oat::core::LimitState::AtMinimum);
                _state               = atMinimum ? oat::core::LimitState::WaitForStopAtMinimum : oat::core::LimitState::WaitForStopAtMaximum;
                _ui.motion->stopSlewing(stopSlewDir);
                _ui.waitUntilStopped(_dir);

                const long currentPos            = _ui.read->getCurrentStepperPosition(_dir);
                const oat::core::SensorConfig sensors = buildSensorConfig();
                const long backSlewDegrees
                    = (_axis == oat::ports::StepperAxis::DEC_STEPS) ? sensors.decEndSwitchBackslewDegrees : sensors.raEndSwitchBackslewDegrees;
                const long distance
                    = oat::core::backOffDistance(_posWhenTriggered, currentPos, backSlewDegrees, _ui.config->getStepsPerDegree(_axis));

                LOG(DEBUG_MOUNT,
                    "[ENDSWITCH]: %s axis stopped at %l after tripping at %l, backing off %l. State is SWITCH_SLEWING_OFF",
                    axisName(_axis),
                    currentPos,
                    _posWhenTriggered,
                    distance);

                _ui.motion->moveStepperBy(_axis, distance);
                _state = atMinimum ? oat::core::LimitState::SlewingOffMinimum : oat::core::LimitState::SlewingOffMaximum;
            }
            break;

        case oat::core::LimitAction::StopTracking:
            LOG(DEBUG_MOUNT,
                "[ENDSWITCH]: Reached maximum position on %s axis while tracking. Stopping tracking. State is now SWITCH_SLEWING_OFF",
                axisName(_axis));
            _ui.motion->stopSlewing(TRACKING);
            _state = oat::core::LimitState::SlewingOffMaximum;
            break;

        case oat::core::LimitAction::ResetAfterMinimum:
            LOG(DEBUG_MOUNT, "[ENDSWITCH]: Reached minimum position on %s axis while NOT tracking. Unexpected.", axisName(_axis));
            _state = oat::core::LimitState::SlewingOffMinimum;
            break;

        case oat::core::LimitAction::None:
        default:
            break;
    }
}

void EndSwitchMonitor::logEvent(oat::core::LimitEvent event)
{
    switch (event)
    {
        case oat::core::LimitEvent::MinimumReached:
            LOG(DEBUG_MOUNT,
                "[ENDSWITCH]: Reached minimum position on %s axis at %l. AxisRunning=%d, Slewing=%d. State is now SWITCH_AT_MINIMUM",
                axisName(_axis),
                _posWhenTriggered,
                (int) _ui.read->isAxisRunning(_axis),
                (int) _ui.motion->isSlewingRAorDEC());
            break;

        case oat::core::LimitEvent::MaximumReached:
            LOG(DEBUG_MOUNT,
                "[ENDSWITCH]: Reached maximum position on %s axis at %l. AxisRunning=%d, Slewing=%d. State is now SWITCH_AT_MAXIMUM",
                axisName(_axis),
                _posWhenTriggered,
                (int) _ui.read->isAxisRunning(_axis),
                (int) _ui.motion->isSlewingRAorDEC());
            break;

        case oat::core::LimitEvent::LeftMinimum:
            LOG(DEBUG_MOUNT, "[ENDSWITCH]: Finished moving off %s axis minimum! State is now SWITCH_INACTIVE", axisName(_axis));
            break;

        case oat::core::LimitEvent::LeftMaximum:
            LOG(DEBUG_MOUNT, "[ENDSWITCH]: Finished moving off %s axis maximum! State is now SWITCH_INACTIVE", axisName(_axis));
            break;

        case oat::core::LimitEvent::None:
        default:
            break;
    }
}

}  // namespace app
}  // namespace oat
