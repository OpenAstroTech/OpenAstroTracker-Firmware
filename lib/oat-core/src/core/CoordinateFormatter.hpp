#pragma once

#include <stddef.h>

namespace oat
{
namespace types
{
class DayTime;      // forward
class Declination;  // forward
}  // namespace types
}  // namespace oat

namespace oat
{
namespace core
{

/// Pure coordinate formatting to char buffers (no Arduino deps).

/// Format RA (hours component) using a printf-style format string.
/// @param buf     output buffer
/// @param bufSize capacity of buf in bytes; the result is truncated to fit
/// @param ra      RA value (hours, minutes, seconds)
/// @param fmt     printf format with 3 %d placeholders for h, m, s
void formatRA(char *buf, size_t bufSize, const oat::types::DayTime &ra, const char *fmt);

/// Format DEC using the formatString mini-language ({d}, {m}, {s}, {+}).
/// @param buf     output buffer, which must be large enough for the result
/// @param dec     DEC value
/// @param fmt     formatString format (e.g. "{d}*{m}'{s}#")
void formatDEC(char *buf, const oat::types::Declination &dec, const char *fmt);

}  // namespace core
}  // namespace oat
