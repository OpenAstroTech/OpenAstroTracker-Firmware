#pragma once

#include "Configuration.hpp"
#include "MountExecutor.hpp"

namespace oat
{
namespace app
{
/// Builds every axis engine this board has and hands them to the mount.
///
/// Engine construction is the last place the platform `#ifdef`s live: on AVR the interrupt
/// steppers are created through `hal/avr/`, everywhere else through `hal::AccelStepperMotor`.
/// That is the composition root's job, and it is why the executor is in `app/` too.
void attachSteppers(oat::app::MountExecutor &mount);

}  // namespace app
}  // namespace oat
