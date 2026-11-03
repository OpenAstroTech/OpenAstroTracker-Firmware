#pragma once

#include "Configuration.hpp"
#include "ports/PortVocabulary.hpp"
#include "UiPorts.hpp"
#include "core/EndSwitchState.hpp"
#include "ports/IEndSwitch.hpp"

namespace oat
{
namespace app
{

/// Binds the end-switch state machine to one mount axis.
///
/// The state machine itself is [`core::pollLimit`](../core/EndSwitchState.hpp) and
/// `core::checkLimit`; this class samples the two switches, keeps the axis' own bookkeeping (the
/// position it latched at, the direction bits) and performs the actions the core asks for.
///
/// `processEndSwitchState()` runs inside the step generator, so its half stays a poll plus a
/// position read — no allocation, no motion calls.
class EndSwitchMonitor
{
  public:
    EndSwitchMonitor(UiPorts &ports, oat::ports::StepperAxis axis, oat::ports::IEndSwitch &minSwitch, oat::ports::IEndSwitch &maxSwitch);

    void processEndSwitchState();

    void checkSwitchState();

  private:
    void logEvent(oat::core::LimitEvent event);

    UiPorts &_ui;
    oat::ports::StepperAxis _axis;
    int _dir;
    volatile long _posWhenTriggered;
    oat::core::LimitState _state;
    oat::ports::IEndSwitch &_minSwitch;
    oat::ports::IEndSwitch &_maxSwitch;
};

}  // namespace app
}  // namespace oat
