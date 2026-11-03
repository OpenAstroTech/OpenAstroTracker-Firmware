#include "adapters/TinyGpsAdapter.hpp"

namespace oat
{
namespace adapters
{

TinyGpsAdapter::TinyGpsAdapter(oat::hal::IGnssReceiver &receiver) : _receiver(receiver)
{
}

bool TinyGpsAdapter::begin()
{
    // Nothing to initialise: the port's owner already opened it, and the decoder starts working
    // on the first byte.
    return true;
}

void TinyGpsAdapter::poll()
{
    _receiver.poll();
}

bool TinyGpsAdapter::hasLocation()
{
    return _receiver.hasLocation();
}

oat::types::GpsFix TinyGpsAdapter::fix()
{
    return _receiver.fix();
}

}  // namespace adapters
}  // namespace oat
