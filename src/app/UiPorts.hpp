#pragma once

#include "ports/PortVocabulary.hpp"
#include "ports/IClock.hpp"
#include "ports/IMountConfiguration.hpp"
#include "ports/IMountMotion.hpp"
#include "ports/IMountOptionalAxes.hpp"
#include "ports/IMountReadModel.hpp"
#include "ports/IMountSettings.hpp"
#include "ports/IMountSiteTime.hpp"
#include "ports/IScheduler.hpp"

namespace oat
{
namespace app
{

/// Everything a menu screen may ask of the mount, as ports.
///
/// The menu screens used to take `app::MountExecutor &` and call ~60 of its methods. They only ever needed the
/// three surfaces the command layer already uses — motion, read model, settings — plus the clock
/// and the scheduler for their waits, so they take those instead. Nothing here is a new
/// capability: each entry is an existing port.
///
/// This is the seam that lets the screens outlive the executor: when the coordinator owns the
/// controllers, it implements the same ports and `UiPorts` is built from it instead.
struct UiPorts {
    oat::ports::IMountMotion *motion        = nullptr;
    oat::ports::IMountConfiguration *config = nullptr;
    oat::ports::IMountReadModel *read       = nullptr;
    oat::ports::IMountSettings *settings    = nullptr;
    oat::ports::IMountSiteTime *siteTime    = nullptr;
    oat::ports::IMountOptionalAxes *axes    = nullptr;
    oat::ports::IClock *clock               = nullptr;
    oat::ports::IScheduler *scheduler       = nullptr;

    /// Same contract as `app::MountExecutor::delay()`: keeps the step generator running for `ms` without
    /// touching `millis()` or `yield()` directly.
    void delay(int ms)
    {
        const unsigned long start = clock->now();
        while (clock->now() - start < static_cast<unsigned long>(ms))
        {
            scheduler->yield();
        }
    }

    /// One main-loop pass of the mount's bookkeeping.
    void tick()
    {
        if (loop != nullptr)
        {
            loop();
        }
    }

    /// Blocks until the axes named by `direction` (the `EAST|WEST|…|FOCUSING` bit set) stop.
    /// Ticks the mount between checks, as `app::MountExecutor::waitUntilStopped()` did.
    void waitUntilStopped(int direction)
    {
        while (((direction & (EAST | WEST)) && read->isAxisRunning(oat::ports::RA_STEPS))
               || ((direction & (NORTH | SOUTH)) && read->isAxisRunning(oat::ports::DEC_STEPS)) || ((direction & FOCUSING) && axes->isRunningFocus()))
        {
            tick();
            scheduler->yield();
        }
    }

    /// The main-loop tick, so a wait keeps the mount's bookkeeping current. Set by the
    /// composition root; a wait with no tick still terminates, just without updating state.
    void (*loop)() = nullptr;
};

}  // namespace app
}  // namespace oat

/// The one instance the firmware uses; defined in `BoardWiring.cpp` next to the object graph it
/// points at. Global so the menu headers, which are included into one translation unit, can name
/// it without a namespace qualifier at ~200 call sites.
extern oat::app::UiPorts ui;
