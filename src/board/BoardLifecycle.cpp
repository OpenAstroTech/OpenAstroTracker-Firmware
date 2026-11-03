#include "board/BoardLifecycle.hpp"

#include "app/AppBootstrap.hpp"
#include "app/MenuHost.hpp"

namespace oat
{
namespace board
{

void system_init()
{
    oat::app::bootstrap();
}

void system_tick()
{
    oat::app::menuLoop();
}

}  // namespace board
}  // namespace oat
