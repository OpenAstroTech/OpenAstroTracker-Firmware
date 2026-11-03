PUSH_NO_WARNINGS
#include <WString.h>  // `String`: the command handler takes one from the transport
POP_NO_WARNINGS
#include "Configuration.hpp"
#include "types/MathUtil.hpp"
#include "ports/ILogger.hpp"
#include "MeadeCommandAdapter.hpp"
#include "WifiControl.hpp"
#include "adapters/DayTimeText.hpp"
#include "types/FocuserDirection.hpp"
#include "adapters/meade/MeadeParser.hpp"

#include <stdarg.h>
#include <string.h>

namespace meade = oat::adapters::meade;

MeadeCommandAdapter *MeadeCommandAdapter::_instance = nullptr;

const char *MeadeCommandAdapter::store(oat::adapters::meade::MeadeResponse &response)
{
    _response = response;
    return _response.c_str();
}

/////////////////////////////
// Create the processor
/////////////////////////////
MeadeCommandAdapter *MeadeCommandAdapter::createProcessor(const MeadeCommandPorts &ports, oat::ports::IDisplay *display)
{
    // Static storage: the firmware has exactly one command layer, built once at boot from the
    // object graph and kept for the lifetime of the program.
    static MeadeCommandAdapter processor(ports, display);
    _instance = &processor;
    return _instance;
}

/////////////////////////////
// Get the singleton
/////////////////////////////
MeadeCommandAdapter *MeadeCommandAdapter::instance()
{
    return _instance;
}

/////////////////////////////
// Constructor
/////////////////////////////
MeadeCommandAdapter::MeadeCommandAdapter(const MeadeCommandPorts &ports, oat::ports::IDisplay *display)
{
    _config               = ports.configuration;
    _motion               = ports.configuration;  // IMountConfiguration extends IMountMotion
    _axes                 = ports.axes;
    _read                 = ports.readModel;
    _siteTime             = ports.siteTime;
    _events               = ports.events;
    _clock                = ports.clock;
    _gyro                 = ports.gyro;
    _gps                  = ports.gps;
    _logRetention         = ports.logRetention;
    _serialControlChanged = ports.serialControlChanged;
    _serialControlContext = ports.serialControlContext;

    // Deferred replies complete on mount events, so the command layer is a subscriber like the
    // status display.
    if (_events != nullptr)
    {
        _events->subscribe(this);
    }

    // Null on a board with no panel, which is why every use is guarded.
    _display = display;
}

MeadeCommandAdapter::~MeadeCommandAdapter()
{
    if (_events != nullptr)
    {
        _events->unsubscribe(this);
    }
}

void MeadeCommandAdapter::deferReply(oat::adapters::meade::ReplyKind kind, oat::types::MountEventType completesOn, uint32_t timeoutMs)
{
    if (_origin == nullptr)
    {
        return;  // nobody to answer: an internally issued command answers inline
    }

    const uint32_t deadline = _clock->now() + timeoutMs;
    if (_pending.add(_origin, kind, completesOn, deadline) == 0)
    {
        LOG(DEBUG_MEADE, "[MEADE]: Deferred reply table full, answering inline");
        return;
    }

    _deferredThisCommand = true;
    LOG(DEBUG_MEADE, "[MEADE]: Reply deferred, %lu ms budget", static_cast<unsigned long>(timeoutMs));
}

void MeadeCommandAdapter::sendPendingReply(const oat::adapters::meade::PendingReply &reply, bool succeeded)
{
    if (reply.out == nullptr)
    {
        return;
    }

    switch (reply.kind)
    {
        case oat::adapters::meade::ReplyKind::SuccessFlag:
            reply.out->writeResponse(succeeded ? "1" : "0");
            break;

        case oat::adapters::meade::ReplyKind::Silent:
            break;  // the slot existed to hold the transport and the deadline, not to say anything
    }
}

void MeadeCommandAdapter::onMountEvent(const oat::types::MountEvent &event)
{
    oat::adapters::meade::PendingReply reply;
    while (_pending.takeCompleted(event.type, reply))
    {
        // A homing failure is the one event that reports its own outcome; the rest completing at
        // all is the success.
        const bool succeeded = (event.type == oat::types::MountEventType::HomingFinished) ? event.succeeded : true;
        LOG(DEBUG_MEADE, "[MEADE]: Deferred reply %u due (%s)", static_cast<unsigned>(reply.correlation), succeeded ? "ok" : "failed");
        sendPendingReply(reply, succeeded);
    }
}

void MeadeCommandAdapter::tick()
{
    if (_clock == nullptr)
    {
        return;
    }

    oat::adapters::meade::PendingReply reply;
    while (_pending.takeExpired(_clock->now(), reply))
    {
        LOG(DEBUG_MEADE, "[MEADE]: Deferred reply %u timed out", static_cast<unsigned>(reply.correlation));
        sendPendingReply(reply, false);
    }
}

void MeadeCommandAdapter::transportGone(oat::ports::ITransport *transport)
{
    _pending.clearFor(transport);
}

uint8_t MeadeCommandAdapter::pendingReplies() const
{
    return _pending.size();
}

/////////////////////////////
// INIT
/////////////////////////////
void MeadeCommandAdapter::setSerialControl(bool active)
{
    if (_serialControlChanged != nullptr)
    {
        _serialControlChanged(active, _serialControlContext);
    }
}

void MeadeCommandAdapter::onEnterSerialControl()
{
    setSerialControl(true);
    if (_display != nullptr)
    {
        _display->writeLine(0, "Remote control");
        _display->writeLine(1, ">SELECT to quit");
    }
}

/////////////////////////////
// GET INFO
/////////////////////////////
// ---- IMeadeGetHandlers callbacks ---------------------------------------

const char *MeadeCommandAdapter::onFirmwareVersion()
{
    return VERSION;
}

const char *MeadeCommandAdapter::onProductName()
{
#ifdef OAM
    return "OpenAstroMount";
#elif defined(OAE)
    return "OpenAstroExplorer";
#else
    return "OpenAstroTracker";
#endif
}

namespace
{
meade::RaCoordinate raFrom(const oat::types::DayTime &t)
{
    return meade::RaCoordinate {
        static_cast<uint8_t>(t.getHours()),
        static_cast<uint8_t>(t.getMinutes()),
        static_cast<uint8_t>(t.getSeconds()),
    };
}

meade::DecCoordinate decFrom(const oat::types::Declination &d, bool northernHemisphere)
{
    // The mount stores DEC as an axis coordinate (0 = pole above the mount);
    // Meade clients expect celestial declination. Apply the hemisphere
    // correction before splitting into components.
    //
    // The split folds the sign into `deg`, where anything between 0 and -1
    // degrees comes back as +0. Read the sign off the undivided total.
    const long celestialSeconds = oat::types::Declination::axisToCelestialSeconds(d.getTotalSeconds(), northernHemisphere);
    int deg, min, sec;
    oat::types::DayTime::splitSeconds(celestialSeconds, deg, min, sec);
    return meade::DecCoordinate {
        static_cast<uint16_t>(deg < 0 ? -deg : deg),
        static_cast<uint8_t>(min),
        static_cast<uint8_t>(sec),
        celestialSeconds < 0,
    };
}

oat::types::Declination decFromWire(meade::DecCoordinate const &d, bool northernHemisphere)
{
    // The parser keeps sign and magnitude apart, and they stay apart all the way
    // into the join. Flattening `negative` back into a signed degrees component
    // here would lose it again for "-00*30:00", which is the whole point of the
    // separate flag. celestialSecondsFrom is the declination counterpart of
    // siteSecondsFrom below.
    return oat::adapters::decFromCelestialSeconds(oat::types::Declination::celestialSecondsFrom(d.degrees, d.minutes, d.seconds, d.negative),
                                             northernHemisphere);
}

// Signed arc-seconds for a magnitude/sign pair. The Latitude and Longitude
// constructors take signed degrees, which cannot express a site between 0 and
// -1 degree, so callers add this total to a zeroed coordinate instead.
long siteSecondsFrom(uint16_t degrees, uint8_t minutes, bool negative)
{
    const long seconds = ((static_cast<long>(degrees) * 60L) + minutes) * 60L;
    return negative ? -seconds : seconds;
}
}  // namespace

meade::RaCoordinate MeadeCommandAdapter::onCurrentRa()
{
    return raFrom(_read->currentRA());
}

meade::RaCoordinate MeadeCommandAdapter::onTargetRa()
{
    return raFrom(_read->targetRA());
}

meade::DecCoordinate MeadeCommandAdapter::onCurrentDec()
{
    return decFrom(_read->currentDEC(), _read->isNorthernHemisphere());
}

meade::DecCoordinate MeadeCommandAdapter::onTargetDec()
{
    return decFrom(_read->targetDEC(), _read->isNorthernHemisphere());
}

const char *MeadeCommandAdapter::onMountStatus()
{
    return _read->getStatusString();
}

bool MeadeCommandAdapter::onIsSlewing()
{
    return _motion->isSlewingRAorDEC();
}

bool MeadeCommandAdapter::onIsTracking()
{
    return _motion->isSlewingTRK();
}

bool MeadeCommandAdapter::onIsGuiding()
{
    return _read->isGuiding();
}

meade::MeadeLatitude MeadeCommandAdapter::onSiteLatitude()
{
    const oat::types::Latitude lat = _siteTime->latitude();
    // getHours() folds the sign into the degrees component, so a site between
    // 0 and -1 degrees reports as +0. Read the sign off the total instead.
    const int degrees = lat.getHours();
    return meade::MeadeLatitude {
        static_cast<uint16_t>(degrees < 0 ? -degrees : degrees),
        static_cast<uint8_t>(lat.getMinutes()),
        lat.getTotalSeconds() < 0,
    };
}

meade::MeadeLongitude MeadeCommandAdapter::onSiteLongitude()
{
    const oat::types::Longitude lon = _siteTime->longitude();
    const int degrees          = lon.getHours();
    return meade::MeadeLongitude {
        static_cast<uint16_t>(degrees < 0 ? -degrees : degrees),
        static_cast<uint8_t>(lon.getMinutes()),
        lon.getTotalSeconds() < 0,
    };
}

int MeadeCommandAdapter::onUtcOffset()
{
    return -_siteTime->getLocalUtcOffset();
}

meade::MeadeLocalTime MeadeCommandAdapter::onLocalTime()
{
    oat::types::DayTime time = _siteTime->getLocalTime();
    return meade::MeadeLocalTime {
        static_cast<uint8_t>(time.getHours()),
        static_cast<uint8_t>(time.getMinutes()),
        static_cast<uint8_t>(time.getSeconds()),
    };
}

meade::MeadeLocalDate MeadeCommandAdapter::onLocalDate()
{
    oat::ports::LocalDate d = _siteTime->getLocalDate();
    return meade::MeadeLocalDate {
        static_cast<uint8_t>(d.month),
        static_cast<uint8_t>(d.day),
        static_cast<uint16_t>(d.year),
    };
}

meade::MeadeClockFormat MeadeCommandAdapter::onClockFormat()
{
    return meade::MeadeClockFormat::Hours24;
}

meade::MeadeTrackingRate MeadeCommandAdapter::onTrackingRate()
{
    return meade::MeadeTrackingRate::Sidereal;
}

const char *MeadeCommandAdapter::onSiteName(uint8_t index)
{
    snprintf(_siteNameScratch, sizeof(_siteNameScratch), "OAT%u", static_cast<unsigned>(index));
    return _siteNameScratch;
}

/////////////////////////////
// GPS CONTROL
/////////////////////////////
bool MeadeCommandAdapter::acquireGpsFix()
{
    if (_gps == nullptr)
    {
        return false;
    }

    _gps->poll();
    const oat::types::GpsFix fix = _gps->fix();

    // The same window the HA screen uses: a fix is usable when the location is valid, recent and
    // not the null island.
    constexpr uint32_t kMaximumFixAgeMs = 30000UL;
    if (!fix.locationValid || (fix.locationAgeMs >= kMaximumFixAgeMs) || (fix.longitude == 0.0))
    {
        return false;
    }

    oat::types::DayTime utcNow(fix.hour, fix.minute, fix.second);
    utcNow.addHours(_siteTime->getLocalUtcOffset());
    _siteTime->setLocalStartTime(utcNow);
    _siteTime->setLocalStartDate(fix.year, fix.month, fix.day);
    _siteTime->setLatitude(oat::types::Latitude(static_cast<float>(fix.latitude)));
    _siteTime->setLongitude(oat::types::Longitude(static_cast<float>(fix.longitude)));
    return true;
}

bool MeadeCommandAdapter::onStartGpsAcquisition(const char *timeoutPayload)
{
#if USE_GPS == 1
    // The requested timeout is honoured as a *budget for this call*, not as something to spin on.
    // It used to busy-wait for up to two minutes inside the handler, with the main loop and the
    // whole command layer stopped — no `:D#`, no `:Q#`, nothing. The protocol already defines the
    // answer for "not yet": this returns 0 and the host asks again, which is what
    // `docs/MEADE-PROTOCOL.md` documents for `:gTnnn#` ("by using a low timeout, you can avoid long
    // pauses and let the user know that it's not ready yet").
    unsigned long budgetMs = 2UL * 60UL * 1000UL;
    if (timeoutPayload != nullptr && timeoutPayload[0] != '\0')
    {
        budgetMs = String(timeoutPayload).toInt();
    }

    // One probe per call, plus a short bounded wait so a fix that is one second away still
    // answers in the same exchange. The cap keeps the handler from ever owning the loop.
    constexpr unsigned long kMaxWaitPerCall = 250UL;
    const uint32_t waitMs                   = (budgetMs < kMaxWaitPerCall) ? static_cast<uint32_t>(budgetMs) : kMaxWaitPerCall;
    const uint32_t deadline                 = _clock->now() + waitMs;

    if (_gps == nullptr)
    {
        LOG(DEBUG_MEADE, "[MEADE]: GPS startup, no receiver on this board");
        return false;
    }

    do
    {
        if (this->acquireGpsFix())
        {
            LOG(DEBUG_MEADE, "[MEADE]: GPS startup, GPS acquired");
            return true;
        }
        _clock->delay(10);
    } while (static_cast<int32_t>(_clock->now() - deadline) < 0);
#else
    (void) timeoutPayload;
#endif
    LOG(DEBUG_MEADE, "[MEADE]: GPS startup, no GPS signal (yet)");
    return false;
}

/////////////////////////////
// SYNC CONTROL
/////////////////////////////
void MeadeCommandAdapter::onSyncToTarget()
{
    _motion->syncPosition(_read->targetRA(), _read->targetDEC());
}

/////////////////////////////
// SET INFO
/////////////////////////////
bool MeadeCommandAdapter::onSetTargetDec(meade::DecCoordinate dec)
{
    _read->targetDEC() = decFromWire(dec, _read->isNorthernHemisphere());
    LOG(DEBUG_MEADE,
        "[MEADE]: SetInfo: Received Target DEC: %s",
        oat::adapters::formatDeclination(_read->targetDEC(), _read->isNorthernHemisphere()));
    return true;
}

bool MeadeCommandAdapter::onSetTargetRa(meade::RaCoordinate ra)
{
    _read->targetRA().set(static_cast<int>(ra.hours), static_cast<int>(ra.minutes), static_cast<int>(ra.seconds));
    LOG(DEBUG_MEADE, "[MEADE]: SetInfo: Received Target RA: %s", oat::adapters::formatDayTime(_read->targetRA()));
    return true;
}

bool MeadeCommandAdapter::onSetLocalSiderealTime(meade::MeadeLocalTime lst)
{
    LOG(DEBUG_MEADE, "[MEADE]: SetInfo: Received LST: %u:%u:%u", lst.hours, lst.minutes, lst.seconds);
    _siteTime->setLST(oat::types::DayTime(static_cast<int>(lst.hours), static_cast<int>(lst.minutes), static_cast<int>(lst.seconds)));
    return true;
}

bool MeadeCommandAdapter::onSetHomePoint()
{
    _motion->setHome(false);
    return true;
}

bool MeadeCommandAdapter::onSetHourAngle(uint8_t hours, uint8_t minutes)
{
    LOG(DEBUG_MEADE, "[MEADE]: SetInfo: Received HA: %u:%u:0", hours, minutes);
    _siteTime->setHA(oat::types::DayTime(static_cast<int>(hours), static_cast<int>(minutes), 0));
    return true;
}

bool MeadeCommandAdapter::onSyncCoordinates(meade::DecCoordinate dec, meade::RaCoordinate ra)
{
    oat::types::Declination decValue = decFromWire(dec, _read->isNorthernHemisphere());
    oat::types::DayTime raValue(static_cast<int>(ra.hours), static_cast<int>(ra.minutes), static_cast<int>(ra.seconds));
    _motion->syncPosition(raValue, decValue);
    return true;
}

bool MeadeCommandAdapter::onSetSiteLatitude(meade::MeadeLatitude lat)
{
    oat::types::Latitude value;
    value.addSeconds(siteSecondsFrom(lat.degrees, lat.minutes, lat.negative));
    _siteTime->setLatitude(value);
    return true;
}

bool MeadeCommandAdapter::onSetSiteLongitude(meade::MeadeLongitude lon)
{
    oat::types::Longitude value;
    value.addSeconds(siteSecondsFrom(lon.degrees, lon.minutes, lon.negative));
    _siteTime->setLongitude(value);
    return true;
}

bool MeadeCommandAdapter::onSetUtcOffset(int hours)
{
    // Wire value is the local-time offset from UTC; the mount stores the
    // inverse so that "local + offset = UTC".
    _siteTime->setLocalUtcOffset(-hours);
    return true;
}

bool MeadeCommandAdapter::onSetLocalTime(meade::MeadeLocalTime t)
{
    _siteTime->setLocalStartTime(oat::types::DayTime(static_cast<int>(t.hours), static_cast<int>(t.minutes), static_cast<int>(t.seconds)));
    return true;
}

bool MeadeCommandAdapter::onSetLocalDate(meade::MeadeLocalDate d)
{
    _siteTime->setLocalStartDate(static_cast<int>(d.year), static_cast<int>(d.month), static_cast<int>(d.day));
    /*
    From https://www.astro.louisville.edu/software/xmtel/archive/xmtel-indi-6.0/xmtel-6.0l/support/lx200/CommandSet.html :
    SC: Calendar: If the date is valid 2 <string>s are returned, each string is 31 bytes long.
    The first is: "Updating planetary data#" followed by a second string of 30 spaces terminated by '#'
    */
    return true;
}

/////////////////////////////
// MOVEMENT
/////////////////////////////
/////////////////////////////
// HOME
/////////////////////////////
void MeadeCommandAdapter::onPark()
{
    _motion->park();
}

void MeadeCommandAdapter::onSlewToHome()
{
    _motion->startSlewingToHome();
}

void MeadeCommandAdapter::onUnpark()
{
    _motion->startSlewing(TRACKING);
}

void MeadeCommandAdapter::onSetAzAltHome()
{
    _axes->setAZALTHome();
}

void MeadeCommandAdapter::onSetSlewRate(uint8_t rate)
{
    _config->setSlewRate(static_cast<int>(rate));
}

bool MeadeCommandAdapter::onIsSlewingRaOrDec()
{
    return _motion->isSlewingRAorDEC();
}

/////////////////////////////
// EXTRA COMMANDS
/////////////////////////////
// ---- IMeadeExtraHandlers overrides ----------------------------------------

void MeadeCommandAdapter::onFactoryReset()
{
    _config->clearConfiguration();
}

void MeadeCommandAdapter::onDriftAlignment(int duration)
{
#if SUPPORT_DRIFT_ALIGNMENT == 1
    // The sequence used to run here, synchronously: stop, three 1.5 s delays and three blocking
    // passes, i.e. ~90 s in which the mount answered nothing because the main loop was inside this
    // handler. It is a phase machine in core/DriftAlignmentController now, ticked from `app::MountExecutor::loop()`.
    if (_display != nullptr)
    {
        _display->writeLine(0, ">Drift Alignment");
    }
    _motion->startDriftAlignment(duration);
#else
    (void) duration;
#endif
}

float MeadeCommandAdapter::onGetRaStepsPerDegree()
{
    return _config->getStepsPerDegree(oat::ports::RA_STEPS);
}
float MeadeCommandAdapter::onGetDecStepsPerDegree()
{
    return _config->getStepsPerDegree(oat::ports::DEC_STEPS);
}
float MeadeCommandAdapter::onGetAltStepsPerDegree()
{
    return _config->getStepsPerDegree(oat::ports::ALTITUDE_STEPS);
}
float MeadeCommandAdapter::onGetAzStepsPerDegree()
{
    return _config->getStepsPerDegree(oat::ports::AZIMUTH_STEPS);
}

oat::adapters::meade::ExtraDecLimits MeadeCommandAdapter::onGetDecLimits()
{
    oat::adapters::meade::ExtraDecLimits lim;
    _config->getDecLimitPositions(lim.lo, lim.hi);
    return lim;
}

float MeadeCommandAdapter::onGetTrackingSpeedCalibration()
{
    return _config->getSpeedCalibration();
}
float MeadeCommandAdapter::onGetRemainingSafeTime()
{
    return _read->checkRALimit();
}
float MeadeCommandAdapter::onGetTrackingSpeed()
{
    return _config->getSpeed(TRACKING);
}
int MeadeCommandAdapter::onGetBacklashSteps()
{
    return _config->getBacklashCorrection();
}
const char *MeadeCommandAdapter::onGetAutoHomingStates()
{
    return _read->getAutoHomingStates();
}

oat::adapters::meade::ExtraAzAltPositions MeadeCommandAdapter::onGetAzAltPositions()
{
    oat::adapters::meade::ExtraAzAltPositions p;
    _axes->getAZALTPositions(p.az, p.alt);
    return p;
}

oat::adapters::meade::ExtraStepperCoords MeadeCommandAdapter::onGetTargetCoordinatePositions(float raCoord, float decCoord)
{
    oat::adapters::meade::ExtraStepperCoords pos;
    _read->calculateStepperPositions(raCoord, decCoord, pos.raPos, pos.decPos);
    return pos;
}

const char *MeadeCommandAdapter::onGetStepperInfo()
{
    return _read->getStepperInfo();
}
const char *MeadeCommandAdapter::onGetMountHardwareInfo()
{
    return _read->getMountHardwareInfo();
}
const char *MeadeCommandAdapter::onGetLogBuffer()
{
    if (_logRetention == nullptr)
    {
        _mountStatusScratch = F("Debugging disabled.#");
        return _mountStatusScratch.c_str();
    }

    char buffer[1024];
    _logRetention->readLog(buffer, sizeof(buffer));
    _mountStatusScratch = buffer;
    return _mountStatusScratch.c_str();
}
long MeadeCommandAdapter::onGetRaHomingOffset()
{
    return _config->getHomingOffset(oat::ports::StepperAxis::RA_STEPS);
}
long MeadeCommandAdapter::onGetDecHomingOffset()
{
    return _config->getHomingOffset(oat::ports::StepperAxis::DEC_STEPS);
}
bool MeadeCommandAdapter::onGetHemisphere()
{
    return _read->isNorthernHemisphere();
}

oat::adapters::meade::ExtraHms MeadeCommandAdapter::onGetHourAngle()
{
    oat::types::DayTime ha = _read->calculateHa();
    oat::adapters::meade::ExtraHms t;
    t.hours   = ha.getHours();
    t.minutes = ha.getMinutes();
    t.seconds = ha.getSeconds();
    return t;
}

oat::adapters::meade::ExtraHms MeadeCommandAdapter::onGetLocalSiderealTime()
{
    oat::types::DayTime lst = _read->calculateLst();
    oat::adapters::meade::ExtraHms t;
    t.hours   = lst.getHours();
    t.minutes = lst.getMinutes();
    t.seconds = lst.getSeconds();
    return t;
}

const char *MeadeCommandAdapter::onGetNetworkStatus()
{
#if (WIFI_ENABLED == 1)
    _mountStatusScratch = wifiControl.getStatus();
    return _mountStatusScratch.c_str();
#else
    return "0,";
#endif
}

void MeadeCommandAdapter::onSetRaStepsPerDegree(float v)
{
    _config->setStepsPerDegree(oat::ports::RA_STEPS, v);
}
void MeadeCommandAdapter::onSetDecStepsPerDegree(float v)
{
    _config->setStepsPerDegree(oat::ports::DEC_STEPS, v);
}
void MeadeCommandAdapter::onSetAzStepsPerDegree(float v)
{
    _config->setStepsPerDegree(oat::ports::AZIMUTH_STEPS, v);
}
void MeadeCommandAdapter::onSetAltStepsPerDegree(float v)
{
    _config->setStepsPerDegree(oat::ports::ALTITUDE_STEPS, v);
}

void MeadeCommandAdapter::onSetDecLimitLower(bool havePayload, float value)
{
    if (havePayload)
    {
        _config->setDecLimitPosition(false, value);
    }
    else
    {
        _config->setDecLimitPosition(false);
    }
}
void MeadeCommandAdapter::onSetDecLimitUpper(bool havePayload, float value)
{
    if (havePayload)
    {
        _config->setDecLimitPosition(true, value);
    }
    else
    {
        _config->setDecLimitPosition(true);
    }
}
void MeadeCommandAdapter::onClearDecLimitLower()
{
    _config->clearDecLimitPosition(false);
}
void MeadeCommandAdapter::onClearDecLimitUpper()
{
    _config->clearDecLimitPosition(true);
}
void MeadeCommandAdapter::onSetTrackingSpeedCalibration(float v)
{
    _config->setSpeedCalibration(v, true);
}
void MeadeCommandAdapter::onSetTrackingStepperPosition(long v)
{
    _motion->setTrackingStepperPos(v);
}
void MeadeCommandAdapter::onSetManualSlewMode(bool enable)
{
    _config->setManualSlewMode(enable);
}
void MeadeCommandAdapter::onSetRaManualSpeed(float v)
{
    _config->setSpeed(oat::ports::RA_STEPS, v);
}
void MeadeCommandAdapter::onSetDecManualSpeed(float v)
{
    _config->setSpeed(oat::ports::DEC_STEPS, v);
}
void MeadeCommandAdapter::onSetBacklashCorrection(int v)
{
    _config->setBacklashCorrection(v);
}
void MeadeCommandAdapter::onSetRaHomingOffset(long v)
{
    _config->setHomingOffset(oat::ports::StepperAxis::RA_STEPS, static_cast<int>(v));
}
void MeadeCommandAdapter::onSetDecHomingOffset(long v)
{
    _config->setHomingOffset(oat::ports::StepperAxis::DEC_STEPS, static_cast<int>(v));
}

bool MeadeCommandAdapter::onLevelIsAvailable()
{
#if USE_GYRO_LEVEL == 1
    return true;
#else
    return false;
#endif
}

oat::adapters::meade::ExtraPitchRoll MeadeCommandAdapter::onLevelGetReferenceAngles()
{
    oat::adapters::meade::ExtraPitchRoll pr;
#if USE_GYRO_LEVEL == 1
    pr.pitch = _config->getPitchCalibrationAngle();
    pr.roll  = _config->getRollCalibrationAngle();
#endif
    return pr;
}

oat::adapters::meade::ExtraPitchRoll MeadeCommandAdapter::onLevelGetCurrentAngles()
{
    oat::adapters::meade::ExtraPitchRoll pr;
#if USE_GYRO_LEVEL == 1
    const oat::ports::GyroAngles angles = _gyro->angles();
    pr.pitch                       = angles.pitch;
    pr.roll                        = angles.roll;
#endif
    return pr;
}

float MeadeCommandAdapter::onLevelGetTemperature()
{
#if USE_GYRO_LEVEL == 1
    return _gyro->temperature();
#else
    return 0.0f;
#endif
}

void MeadeCommandAdapter::onLevelSetReferencePitch(float v)
{
#if USE_GYRO_LEVEL == 1
    _config->setPitchCalibrationAngle(v);
#else
    (void) v;
#endif
}
void MeadeCommandAdapter::onLevelSetReferenceRoll(float v)
{
#if USE_GYRO_LEVEL == 1
    _config->setRollCalibrationAngle(v);
#else
    (void) v;
#endif
}
void MeadeCommandAdapter::onLevelStartup()
{
#if USE_GYRO_LEVEL == 1
    _gyro->begin();
#endif
}
void MeadeCommandAdapter::onLevelShutdown()
{
#if USE_GYRO_LEVEL == 1
    _gyro->shutdown();
#endif
}

/////////////////////////////
// QUIT
/////////////////////////////
void MeadeCommandAdapter::onStopAll()
{
    // :Q# stops all motors but remains in Control mode.
    //
    // It used to block here until every axis had finished decelerating. That made an abort take
    // as long as the slowest ramp, with the main loop inside `waitUntilAllStopped()` and no
    // telemetry answered — a host that sends :Q# and then polls :D# was waiting for a reply the
    // mount could not give until it stopped. The axes decelerate on their own now and :D#
    // answers from MountState.
    _motion->stopSlewing(ALL_DIRECTIONS | TRACKING);
    _motion->stopSlewing(oat::ports::AZIMUTH_STEPS);
    _motion->stopSlewing(oat::ports::ALTITUDE_STEPS);
    _motion->stopSlewing(oat::ports::FOCUS_STEPS);
}

void MeadeCommandAdapter::onStopDirectionalAll()
{
    _motion->stopSlewing(ALL_DIRECTIONS);
}

void MeadeCommandAdapter::onStopEast()
{
    _motion->stopSlewing(EAST);
}

void MeadeCommandAdapter::onStopWest()
{
    _motion->stopSlewing(WEST);
}

void MeadeCommandAdapter::onStopNorth()
{
    _motion->stopSlewing(NORTH);
}

void MeadeCommandAdapter::onStopSouth()
{
    _motion->stopSlewing(SOUTH);
}

void MeadeCommandAdapter::onQuitControlMode()
{
    // :Qq# does not stop motors, just leaves Control mode.
    setSerialControl(false);
    // The menu row is repainted by the loop on its next pass; nothing to do here.
}

/////////////////////////////
// Set Slew Rates
/////////////////////////////
/////////////////////////////
// FOCUS COMMANDS
/////////////////////////////
void MeadeCommandAdapter::onFocusContinuousIn()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus focusContinuousMove IN");
    _axes->focusContinuousMove(oat::types::FOCUS_BACKWARD);
#endif
}

void MeadeCommandAdapter::onFocusContinuousOut()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus focusContinuousMove OUT");
    _axes->focusContinuousMove(oat::types::FOCUS_FORWARD);
#endif
}

void MeadeCommandAdapter::onFocusMoveBy(long steps)
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus move by %l steps", steps);
    _axes->focusMoveBy(steps);
#else
    (void) steps;
#endif
}

void MeadeCommandAdapter::onFocusSetSpeedByRate(int rate)
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus setSpeed %d", rate);
    _axes->focusSetSpeedByRate(rate);
#else
    (void) rate;
#endif
}

void MeadeCommandAdapter::onFocusStop()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus stop");
    _axes->focusStop();
#endif
}

long MeadeCommandAdapter::onFocusGetPosition()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus get stepperPosition");
    return _axes->focusGetStepperPosition();
#else
    return 0L;
#endif
}

bool MeadeCommandAdapter::onFocusIsAvailable()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    return true;
#else
    return false;
#endif
}

void MeadeCommandAdapter::onFocusSetPosition(long steps)
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus set stepperPosition %d", steps);
    _axes->focusSetStepperPosition(steps);
#else
    (void) steps;
#endif
}

bool MeadeCommandAdapter::onFocusGetState()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus isRunningFocus");
    return _axes->isRunningFocus();
#else
    return false;
#endif
}

// ---------------------------------------------------------------------------
// IMeadeMovementHandlers overrides — bridge the parser-side callbacks to
// `_mount`. Hardware-feature guards (AZ/ALT stepper presence, Hall-sensor
// auto-home) live here so the dispatcher stays hardware-agnostic.
// ---------------------------------------------------------------------------

namespace
{
uint8_t toMountDirection(oat::adapters::meade::MoveDirection dir)
{
    switch (dir)
    {
        case oat::adapters::meade::MoveDirection::North:
            return NORTH;
        case oat::adapters::meade::MoveDirection::South:
            return SOUTH;
        case oat::adapters::meade::MoveDirection::West:
            return WEST;
        case oat::adapters::meade::MoveDirection::East:
        default:
            return EAST;
    }
}
}  // namespace

void MeadeCommandAdapter::onStartSlewToTarget()
{
    _motion->startSlewingToTarget();
}

void MeadeCommandAdapter::onTrackingOn()
{
    _motion->startSlewing(TRACKING);
}

void MeadeCommandAdapter::onTrackingOff()
{
    _motion->stopSlewing(TRACKING);
}

void MeadeCommandAdapter::onGuidePulse(oat::adapters::meade::MoveDirection dir, int durationMs)
{
    _motion->guidePulse(toMountDirection(dir), durationMs);
}

void MeadeCommandAdapter::onMoveAzAltHome()
{
    LOG(DEBUG_MEADE, "[MEADE]: Move AZ and ALT to home");
    _axes->moveAZALTToHome();
}

void MeadeCommandAdapter::onMoveAzimuth(float arcMinutes)
{
#if (AZ_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Move AZ by %f arcmins", arcMinutes);
    _axes->moveBy(oat::ports::AZIMUTH_STEPS, arcMinutes);
#else
    (void) arcMinutes;
#endif
}

void MeadeCommandAdapter::onMoveAltitude(float arcMinutes)
{
#if (ALT_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Move ALT by %f arcmins", arcMinutes);
    _axes->moveBy(oat::ports::ALTITUDE_STEPS, arcMinutes);
#else
    (void) arcMinutes;
#endif
}

void MeadeCommandAdapter::onSlewEast()
{
    _motion->startSlewing(EAST);
}

void MeadeCommandAdapter::onSlewWest()
{
    _motion->startSlewing(WEST);
}

void MeadeCommandAdapter::onSlewNorth()
{
    _motion->startSlewing(NORTH);
}

void MeadeCommandAdapter::onSlewSouth()
{
    _motion->startSlewing(SOUTH);
}

void MeadeCommandAdapter::onMoveStepper(oat::adapters::meade::MovementAxis axis, long steps)
{
    LOG(DEBUG_MEADE, "[MEADE]: MoveStepper: %l steps on axis %d", steps, static_cast<int>(axis));
    switch (axis)
    {
        case oat::adapters::meade::MovementAxis::Ra:
            _motion->moveStepperBy(oat::ports::RA_STEPS, steps);
            break;
        case oat::adapters::meade::MovementAxis::Dec:
            _motion->moveStepperBy(oat::ports::DEC_STEPS, steps);
            break;
        case oat::adapters::meade::MovementAxis::Azimuth:
            _motion->moveStepperBy(oat::ports::AZIMUTH_STEPS, steps);
            break;
        case oat::adapters::meade::MovementAxis::Altitude:
            _motion->moveStepperBy(oat::ports::ALTITUDE_STEPS, steps);
            break;
        case oat::adapters::meade::MovementAxis::Focus:
            _motion->moveStepperBy(oat::ports::FOCUS_STEPS, steps);
            break;
    }
}

bool MeadeCommandAdapter::onHomeRa(int direction, const char *distancePayload)
{
#if USE_HALL_SENSOR_RA_AUTOHOME == 1
    int distance = RA_HOMING_SENSOR_SEARCH_DEGREES;
    if (distancePayload != nullptr && distancePayload[0] != '\0')
    {
        distance = oat::types::clamp(static_cast<int>(strtol(distancePayload, nullptr, 10)), 5, 75);
        LOG(DEBUG_MEADE, "[MEADE]: RA AutoHome by %dh", distance);
    }
    return _motion->findHomeByHallSensor(oat::ports::StepperAxis::RA_STEPS, direction, distance);
#else
    (void) direction;
    (void) distancePayload;
    return false;
#endif
}

bool MeadeCommandAdapter::onHomeDec(int direction, const char *distancePayload)
{
#if USE_HALL_SENSOR_DEC_AUTOHOME == 1
    int distance = DEC_HOMING_SENSOR_SEARCH_DEGREES;
    if (distancePayload != nullptr && distancePayload[0] != '\0')
    {
        distance = oat::types::clamp(static_cast<int>(strtol(distancePayload, nullptr, 10)), 5, 75);
        LOG(DEBUG_MEADE, "[MEADE]: DEC AutoHome by %dh", distance);
    }
    return _motion->findHomeByHallSensor(oat::ports::StepperAxis::DEC_STEPS, direction, distance);
#else
    (void) direction;
    (void) distancePayload;
    return false;
#endif
}

const char *MeadeCommandAdapter::processCommand(String inCmd, oat::ports::ITransport *origin)
{
    LOG(DEBUG_MEADE, "[MEADE]: Received command   '%s'", inCmd.c_str());
    _read->commandReceived();
    _origin              = origin;
    _deferredThisCommand = false;
    _response.clearDeferral();  // the response object is reused between commands
    meade::dispatchMeadeCommand(_response, inCmd.c_str(), *this);

    if (_deferredThisCommand || _response.deferred())
    {
        // The handler took ownership of the reply: it will write the bytes through the transport
        // it arrived on when the work finishes. Returning an empty string here is not the same as
        // "no reply" -- the transports treat both as nothing to send, but the deferral is what
        // tells the caller a reply is still owed.
        LOG(DEBUG_MEADE, "[MEADE]: Deferred reply owed for '%s'", inCmd.c_str());
        return "";
    }

    return _response.c_str();
}
