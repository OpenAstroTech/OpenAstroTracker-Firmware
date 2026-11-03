#pragma once

#include "hal/ISystemClock.hpp"
#include "ports/IScheduler.hpp"

namespace oat
{
namespace adapters
{

/// `ports::IScheduler` over `hal::ISystemClock::yield()`.
///
/// Yielding is a platform service like the clock it is paired with, so it lives in the same HAL
/// capability: this adapter is the one line between the domain's scheduling port and that
/// capability, and it names no runtime type.
class SystemScheduler final : public oat::ports::IScheduler
{
  public:
    explicit SystemScheduler(oat::hal::ISystemClock &clock);

    void yield() override;

  private:
    oat::hal::ISystemClock &_clock;
};

}  // namespace adapters
}  // namespace oat
