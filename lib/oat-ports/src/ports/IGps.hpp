#pragma once

#include <stdint.h>

#include "types/GpsFix.hpp"

namespace oat
{
namespace ports
{

/// The optional GPS receiver, as the mount uses it: a fix to read, nothing else.
///
/// The receiver's own decoding lives in `hal::IGnssReceiver`; the domain only polls and reads a
/// snapshot. A board without a receiver holds nothing at all, and the caller checks for a `nullptr`
/// before polling.
class IGps
{
  public:
    virtual ~IGps()
    {
    }

    /// Brings the receiver up. False when the stream cannot be opened; the caller may still poll,
    /// but no fix will ever arrive.
    virtual bool begin() = 0;

    /// Pumps the receiver's serial stream. Call once per main-loop iteration.
    virtual void poll() = 0;

    /// True once the receiver has reported a valid location at least once.
    virtual bool hasLocation() = 0;

    /// The current snapshot. All zero/false until the receiver has produced a fix.
    virtual oat::types::GpsFix fix() = 0;
};

}  // namespace ports
}  // namespace oat
