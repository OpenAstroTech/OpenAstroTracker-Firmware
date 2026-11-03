#pragma once

#include <stdint.h>

namespace oat
{
namespace types
{

/// One snapshot of the GPS receiver's state, flattened from the library's nested
/// objects so no library type crosses the port.
///
/// The two halves are independent: a receiver can have a location fix before it has decoded the
/// date and time, and the reverse. Check the matching `*Valid` flag before reading either group.
struct GpsFix {
    /// True when the `latitude`/`longitude` pair below is a real fix.
    bool locationValid;
    /// Degrees, positive north.
    double latitude;
    /// Degrees, positive east.
    double longitude;
    /// Age of the last valid location update in milliseconds.
    uint32_t locationAgeMs;

    /// True when the date and time below have been decoded since the receiver started.
    bool dateTimeValid;
    /// Full year, e.g. 2026.
    uint16_t year;
    /// 1-12.
    uint8_t month;
    /// 1-31.
    uint8_t day;
    /// 0-23, UTC as the satellites report it.
    uint8_t hour;
    /// 0-59.
    uint8_t minute;
    /// 0-59.
    uint8_t second;

    /// Satellites used in the current solution; 0 until the receiver has one.
    uint8_t satellites;
};

}  // namespace types
}  // namespace oat
