#include "CoordinateFormatter.hpp"
#include "types/DayTime.hpp"
#include "types/Declination.hpp"
#include <stdio.h>

namespace oat
{
namespace core
{

void formatRA(char *buf, size_t bufSize, const oat::types::DayTime &ra, const char *fmt)
{
    int h, m, s;
    ra.getTime(h, m, s);
    snprintf(buf, bufSize, fmt, h, m, s);
}

void formatDEC(char *buf, const oat::types::Declination &dec, const char *fmt)
{
    dec.formatString(buf, fmt);
}

}  // namespace core
}  // namespace oat
