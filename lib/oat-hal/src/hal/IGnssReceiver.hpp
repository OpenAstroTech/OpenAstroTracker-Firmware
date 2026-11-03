#pragma once

#include "types/GpsFix.hpp"

namespace oat
{
namespace hal
{

/// A GNSS receiver as a hardware capability: it decodes whatever arrives on its port and reports a
/// fix.
///
/// The decoder library (TinyGPS++, and any replacement for it) stays inside the backend under
/// `hal/<platform>/`, so the firmware above this interface never names it. `ports::IGps` is what
/// the domain consumes; `adapters::TinyGpsAdapter` is the one line between them.
class IGnssReceiver
{
  public:
    virtual ~IGnssReceiver()
    {
    }

    /// Pumps the receiver's port and feeds the decoder. Call once per main-loop iteration.
    virtual void poll() = 0;

    /// True once the receiver has reported a valid location at least once.
    virtual bool hasLocation() = 0;

    /// The current snapshot. All zero/false until the receiver has produced a fix.
    virtual oat::types::GpsFix fix() = 0;
};

}  // namespace hal
}  // namespace oat
