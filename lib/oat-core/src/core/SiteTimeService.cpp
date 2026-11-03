#include "SiteTimeService.hpp"

#include "SiderealClock.hpp"

namespace oat
{
namespace core
{
SiteTimeService::LatitudeObserver SiteTimeService::noObserver()
{
    LatitudeObserver observer = {nullptr, nullptr};
    return observer;
}

SiteTimeService::SiteTimeService(
    oat::core::SiteTime &siteTime, oat::ports::IClock &clock, oat::ports::IMountSettings &store, LatitudeObserver observer, Constants constants)
    : _siteTime(siteTime), _clock(clock), _store(store), _observer(observer), _constants(constants)
{
}

oat::types::Latitude SiteTimeService::latitude() const
{
    return _siteTime.latitude();
}

oat::types::Longitude SiteTimeService::longitude() const
{
    return _siteTime.longitude();
}

void SiteTimeService::setLatitude(const oat::types::Latitude &latitude)
{
    _siteTime.setLatitude(latitude);
    _store.storeLatitude(latitude);

    // Reconfiguring the hemisphere stops the axes and inverts their direction pins, so the mount
    // does it; all this service knows is that the sign matters.
    if (_observer.valid())
    {
        _observer.onChanged(_observer.context, latitude.getTotalHours() > 0);
    }
}

void SiteTimeService::setLongitude(const oat::types::Longitude &longitude)
{
    _siteTime.setLongitude(longitude);
    _store.storeLongitude(longitude);

    reanchorSiderealTime();
}

oat::types::DayTime SiteTimeService::getLocalTime()
{
    return _siteTime.localTimeAt(_clock.now());
}

oat::types::DayTime SiteTimeService::getUtcTime()
{
    return _siteTime.utcTimeAt(_clock.now());
}

oat::ports::LocalDate SiteTimeService::getLocalDate()
{
    const oat::core::CalendarDate date = _siteTime.localDateAt(_clock.now());
    return {date.year, date.month, date.day};
}

int SiteTimeService::getLocalUtcOffset() const
{
    return _siteTime.localUtcOffset();
}

void SiteTimeService::setLocalUtcOffset(int offset)
{
    _siteTime.setLocalUtcOffset(offset);
    _store.storeUtcOffset(_siteTime.localUtcOffset());

    reanchorSiderealTime();
}

void SiteTimeService::setLocalStartTime(const oat::types::DayTime &time)
{
    _siteTime.setLocalStartTime(time, _clock.now());

    reanchorSiderealTime();
}

void SiteTimeService::setLocalStartDate(int year, int month, int day)
{
    _siteTime.setLocalStartDate({year, month, day});

    reanchorSiderealTime();
}

void SiteTimeService::setLST(const oat::types::DayTime &lst)
{
    _siteTime.setLst(lst);
    _siteTime.adjustRaZeroPoint(_constants.raZeroPointShiftHours);
}

void SiteTimeService::setHA(const oat::types::DayTime &ha)
{
    setLST(oat::core::SiderealClock::lstFromHourAngle(ha, _constants.polarisRaHour, _constants.polarisRaMinute, _constants.polarisRaSecond));
}

void SiteTimeService::reanchorSiderealTime()
{
    // Recompute from the clock rather than from the old value: the site or the time just changed,
    // so the previous sidereal time is stale.
    setLST(_siteTime.lstAt(_clock.now()));
}

}  // namespace core
}  // namespace oat
