#include "adapters/SystemScheduler.hpp"

namespace oat
{
namespace adapters
{

SystemScheduler::SystemScheduler(oat::hal::ISystemClock &clock) : _clock(clock)
{
}

void SystemScheduler::yield()
{
    _clock.yield();
}

}  // namespace adapters
}  // namespace oat
