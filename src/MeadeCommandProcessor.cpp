#include "inc/Globals.hpp"
#include "../Configuration.hpp"
#include "Utility.hpp"
#include "LcdMenu.hpp"
#include "Mount.hpp"
#include "MeadeCommandProcessor.hpp"
#include "WifiControl.hpp"
#include "WifiSettings.hpp"
#include "Gyro.hpp"
#include "core/meade/MeadeParser.hpp"

#include <stdarg.h>
#include <string.h>

#if defined(ESP32)
    #include <esp_ota_ops.h>

    #if (WIFI_OTA_ENABLED == 1) && (!defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) || !defined(CONFIG_APP_ROLLBACK_ENABLE))
        #error WiFi OTA requires an ESP32 framework and bootloader built with app rollback enabled
    #endif

    #if (WIFI_OTA_ENABLED == 1)
// Override Arduino's weak C hook: do not confirm a trial image at boot. :XSOTA# or the Wi-Fi OTA self-test confirms it.
// Builds without Wi-Fi OTA keep Arduino's default, which confirms the image at boot.
extern "C" bool verifyRollbackLater()
{
    return true;
}
    #endif
#endif

#if USE_GPS == 1
bool gpsAqcuisitionComplete(int &indicator);  // defined in c72_menuHA_GPS.hpp
#endif

namespace meade = oat::core::meade;

MeadeCommandProcessor *MeadeCommandProcessor::_instance = nullptr;

const char *MeadeCommandProcessor::store(oat::core::meade::MeadeResponse &response)
{
    _response = response;
    return _response.c_str();
}

/////////////////////////////
// Create the processor
/////////////////////////////
MeadeCommandProcessor *MeadeCommandProcessor::createProcessor(Mount *mount, LcdMenu *lcdMenu)
{
    _instance = new MeadeCommandProcessor(mount, lcdMenu);
    return _instance;
}

/////////////////////////////
// Get the singleton
/////////////////////////////
MeadeCommandProcessor *MeadeCommandProcessor::instance()
{
    return _instance;
}

/////////////////////////////
// Constructor
/////////////////////////////
MeadeCommandProcessor::MeadeCommandProcessor(Mount *mount, LcdMenu *lcdMenu)
{
    _mount = mount;

    // In case of DISPLAY_TYPE_NONE mode, the lcdMenu is just an empty shell class to save having to null check everywhere
    _lcdMenu = lcdMenu;
}

/////////////////////////////
// INIT
/////////////////////////////
void MeadeCommandProcessor::onEnterSerialControl()
{
    inSerialControl = true;
    _lcdMenu->setCursor(0, 0);
    _lcdMenu->printMenu("Remote control");
    _lcdMenu->setCursor(0, 1);
    _lcdMenu->printMenu(">SELECT to quit");
}

/////////////////////////////
// GET INFO
/////////////////////////////
// ---- IMeadeGetHandlers callbacks ---------------------------------------

const char *MeadeCommandProcessor::onFirmwareVersion()
{
    return VERSION;
}

const char *MeadeCommandProcessor::onProductName()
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
meade::RaCoordinate raFrom(const DayTime &t)
{
    return meade::RaCoordinate {
        static_cast<uint8_t>(t.getHours()),
        static_cast<uint8_t>(t.getMinutes()),
        static_cast<uint8_t>(t.getSeconds()),
    };
}

meade::DecCoordinate decFrom(const Declination &d)
{
    // The mount stores DEC as an axis coordinate (0 = pole above the mount);
    // Meade clients expect celestial declination. Apply the hemisphere
    // correction before splitting into components.
    int deg, min, sec;
    d.getCelestialDegrees(deg, min, sec);
    // getCelestialDegrees folds the sign into `deg`, where anything between 0
    // and -1 degrees comes back as +0. Read the sign off the undivided total.
    const long celestialSeconds = Declination::axisToCelestialSeconds(d.getTotalSeconds(), inNorthernHemisphere);
    return meade::DecCoordinate {
        static_cast<uint16_t>(deg < 0 ? -deg : deg),
        static_cast<uint8_t>(min),
        static_cast<uint8_t>(sec),
        celestialSeconds < 0,
    };
}

Declination decFromWire(meade::DecCoordinate const &d)
{
    // The parser keeps sign and magnitude apart, and they stay apart all the way
    // into the join. Flattening `negative` back into a signed degrees component
    // here would lose it again for "-00*30:00", which is the whole point of the
    // separate flag. celestialSecondsFrom is the declination counterpart of
    // siteSecondsFrom below.
    return Declination::fromCelestialSeconds(core::Declination::celestialSecondsFrom(d.degrees, d.minutes, d.seconds, d.negative));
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

meade::RaCoordinate MeadeCommandProcessor::onCurrentRa()
{
    return raFrom(_mount->currentRA());
}

meade::RaCoordinate MeadeCommandProcessor::onTargetRa()
{
    return raFrom(_mount->targetRA());
}

meade::DecCoordinate MeadeCommandProcessor::onCurrentDec()
{
    return decFrom(_mount->currentDEC());
}

meade::DecCoordinate MeadeCommandProcessor::onTargetDec()
{
    return decFrom(_mount->targetDEC());
}

const char *MeadeCommandProcessor::onMountStatus()
{
    _mountStatusScratch = _mount->getStatusString();
    return _mountStatusScratch.c_str();
}

bool MeadeCommandProcessor::onIsSlewing()
{
    return _mount->isSlewingRAorDEC();
}

bool MeadeCommandProcessor::onIsTracking()
{
    return _mount->isSlewingTRK();
}

bool MeadeCommandProcessor::onIsGuiding()
{
    return _mount->isGuiding();
}

meade::MeadeLatitude MeadeCommandProcessor::onSiteLatitude()
{
    const Latitude lat = _mount->latitude();
    // getHours() folds the sign into the degrees component, so a site between
    // 0 and -1 degrees reports as +0. Read the sign off the total instead.
    const int degrees = lat.getHours();
    return meade::MeadeLatitude {
        static_cast<uint16_t>(degrees < 0 ? -degrees : degrees),
        static_cast<uint8_t>(lat.getMinutes()),
        lat.getTotalSeconds() < 0,
    };
}

meade::MeadeLongitude MeadeCommandProcessor::onSiteLongitude()
{
    const Longitude lon = _mount->longitude();
    const int degrees   = lon.getHours();
    return meade::MeadeLongitude {
        static_cast<uint16_t>(degrees < 0 ? -degrees : degrees),
        static_cast<uint8_t>(lon.getMinutes()),
        lon.getTotalSeconds() < 0,
    };
}

int MeadeCommandProcessor::onUtcOffset()
{
    return -_mount->getLocalUtcOffset();
}

meade::MeadeLocalTime MeadeCommandProcessor::onLocalTime()
{
    DayTime time = _mount->getLocalTime();
    return meade::MeadeLocalTime {
        static_cast<uint8_t>(time.getHours()),
        static_cast<uint8_t>(time.getMinutes()),
        static_cast<uint8_t>(time.getSeconds()),
    };
}

meade::MeadeLocalDate MeadeCommandProcessor::onLocalDate()
{
    ::LocalDate d = _mount->getLocalDate();
    return meade::MeadeLocalDate {
        static_cast<uint8_t>(d.month),
        static_cast<uint8_t>(d.day),
        static_cast<uint16_t>(d.year),
    };
}

meade::MeadeClockFormat MeadeCommandProcessor::onClockFormat()
{
    return meade::MeadeClockFormat::Hours24;
}

meade::MeadeTrackingRate MeadeCommandProcessor::onTrackingRate()
{
    return meade::MeadeTrackingRate::Sidereal;
}

const char *MeadeCommandProcessor::onSiteName(uint8_t index)
{
    snprintf(_siteNameScratch, sizeof(_siteNameScratch), "OAT%u", static_cast<unsigned>(index));
    return _siteNameScratch;
}

/////////////////////////////
// GPS CONTROL
/////////////////////////////
bool MeadeCommandProcessor::onStartGpsAcquisition(const char *timeoutPayload)
{
#if USE_GPS == 1
    unsigned long timeoutLen = 2UL * 60UL * 1000UL;
    if (timeoutPayload != nullptr && timeoutPayload[0] != '\0')
    {
        timeoutLen = String(timeoutPayload).toInt();
    }
    unsigned long timeoutTime = millis() + timeoutLen;
    int indicator             = 0;
    while (millis() < timeoutTime)
    {
        if (gpsAqcuisitionComplete(indicator))
        {
            LOG(DEBUG_MEADE, "[MEADE]: GPS startup, GPS acquired");
            return true;
        }
    }
#else
    (void) timeoutPayload;
#endif
    LOG(DEBUG_MEADE, "[MEADE]: GPS startup, no GPS signal");
    return false;
}

/////////////////////////////
// SYNC CONTROL
/////////////////////////////
void MeadeCommandProcessor::onSyncToTarget()
{
    _mount->syncPosition(_mount->targetRA(), _mount->targetDEC());
}

/////////////////////////////
// SET INFO
/////////////////////////////
bool MeadeCommandProcessor::onSetTargetDec(meade::DecCoordinate dec)
{
    _mount->targetDEC() = decFromWire(dec);
    LOG(DEBUG_MEADE, "[MEADE]: SetInfo: Received Target DEC: %s", _mount->targetDEC().ToString());
    return true;
}

bool MeadeCommandProcessor::onSetTargetRa(meade::RaCoordinate ra)
{
    _mount->targetRA().set(static_cast<int>(ra.hours), static_cast<int>(ra.minutes), static_cast<int>(ra.seconds));
    LOG(DEBUG_MEADE, "[MEADE]: SetInfo: Received Target RA: %s", _mount->targetRA().ToString());
    return true;
}

bool MeadeCommandProcessor::onSetLocalSiderealTime(meade::MeadeLocalTime lst)
{
    LOG(DEBUG_MEADE, "[MEADE]: SetInfo: Received LST: %u:%u:%u", lst.hours, lst.minutes, lst.seconds);
    _mount->setLST(DayTime(static_cast<int>(lst.hours), static_cast<int>(lst.minutes), static_cast<int>(lst.seconds)));
    return true;
}

bool MeadeCommandProcessor::onSetHomePoint()
{
    _mount->setHome(false);
    return true;
}

bool MeadeCommandProcessor::onSetHourAngle(uint8_t hours, uint8_t minutes)
{
    LOG(DEBUG_MEADE, "[MEADE]: SetInfo: Received HA: %u:%u:0", hours, minutes);
    _mount->setHA(DayTime(static_cast<int>(hours), static_cast<int>(minutes), 0));
    return true;
}

bool MeadeCommandProcessor::onSyncCoordinates(meade::DecCoordinate dec, meade::RaCoordinate ra)
{
    Declination decValue = decFromWire(dec);
    DayTime raValue(static_cast<int>(ra.hours), static_cast<int>(ra.minutes), static_cast<int>(ra.seconds));
    _mount->syncPosition(raValue, decValue);
    return true;
}

bool MeadeCommandProcessor::onSetSiteLatitude(meade::MeadeLatitude lat)
{
    Latitude value;
    value.addSeconds(siteSecondsFrom(lat.degrees, lat.minutes, lat.negative));
    _mount->setLatitude(value);
    return true;
}

bool MeadeCommandProcessor::onSetSiteLongitude(meade::MeadeLongitude lon)
{
    Longitude value;
    value.addSeconds(siteSecondsFrom(lon.degrees, lon.minutes, lon.negative));
    _mount->setLongitude(value);
    return true;
}

bool MeadeCommandProcessor::onSetUtcOffset(int hours)
{
    // Wire value is the local-time offset from UTC; the mount stores the
    // inverse so that "local + offset = UTC".
    _mount->setLocalUtcOffset(-hours);
    return true;
}

bool MeadeCommandProcessor::onSetLocalTime(meade::MeadeLocalTime t)
{
    _mount->setLocalStartTime(DayTime(static_cast<int>(t.hours), static_cast<int>(t.minutes), static_cast<int>(t.seconds)));
    return true;
}

bool MeadeCommandProcessor::onSetLocalDate(meade::MeadeLocalDate d)
{
    _mount->setLocalStartDate(static_cast<int>(d.year), static_cast<int>(d.month), static_cast<int>(d.day));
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
void MeadeCommandProcessor::onPark()
{
    _mount->park();
}

void MeadeCommandProcessor::onSlewToHome()
{
    _mount->startSlewingToHome();
}

void MeadeCommandProcessor::onUnpark()
{
    _mount->startSlewing(TRACKING);
}

void MeadeCommandProcessor::onSetAzAltHome()
{
    _mount->setAZALTHome();
}

void MeadeCommandProcessor::onSetSlewRate(uint8_t rate)
{
    _mount->setSlewRate(static_cast<int>(rate));
}

bool MeadeCommandProcessor::onIsSlewingRaOrDec()
{
    return _mount->isSlewingRAorDEC();
}

/////////////////////////////
// EXTRA COMMANDS
/////////////////////////////
// ---- IMeadeExtraHandlers overrides ----------------------------------------

void MeadeCommandProcessor::onFactoryReset()
{
    _mount->clearConfiguration();
}

void MeadeCommandProcessor::onDriftAlignment(int duration)
{
#if SUPPORT_DRIFT_ALIGNMENT == 1
    _lcdMenu->setCursor(0, 0);
    _lcdMenu->printMenu(">Drift Alignment");
    _lcdMenu->setCursor(0, 1);
    _lcdMenu->printMenu("Pause 1.5s....");
    _mount->stopSlewing(ALL_DIRECTIONS | TRACKING);
    _mount->waitUntilStopped(ALL_DIRECTIONS);
    _mount->delay(1500);
    _lcdMenu->setCursor(0, 1);
    _lcdMenu->printMenu("Eastward pass...");
    _mount->runDriftAlignmentPhase(EAST, duration);
    _lcdMenu->setCursor(0, 1);
    _lcdMenu->printMenu("Pause 1.5s....");
    _mount->delay(1500);
    _lcdMenu->printMenu("Westward pass...");
    _mount->runDriftAlignmentPhase(WEST, duration);
    _lcdMenu->setCursor(0, 1);
    _lcdMenu->printMenu("Pause 1.5s....");
    _mount->delay(1500);
    _lcdMenu->printMenu("Reset _mount->..");
    _mount->runDriftAlignmentPhase(0, duration);
    _lcdMenu->setCursor(0, 1);
    _mount->startSlewing(TRACKING);
#else
    (void) duration;
#endif
}

float MeadeCommandProcessor::onGetRaStepsPerDegree()
{
    return _mount->getStepsPerDegree(RA_STEPS);
}
float MeadeCommandProcessor::onGetDecStepsPerDegree()
{
    return _mount->getStepsPerDegree(DEC_STEPS);
}
float MeadeCommandProcessor::onGetAltStepsPerDegree()
{
    return _mount->getStepsPerDegree(ALTITUDE_STEPS);
}
float MeadeCommandProcessor::onGetAzStepsPerDegree()
{
    return _mount->getStepsPerDegree(AZIMUTH_STEPS);
}

oat::core::meade::ExtraDecLimits MeadeCommandProcessor::onGetDecLimits()
{
    oat::core::meade::ExtraDecLimits lim;
    _mount->getDecLimitPositions(lim.lo, lim.hi);
    return lim;
}

float MeadeCommandProcessor::onGetTrackingSpeedCalibration()
{
    return _mount->getSpeedCalibration();
}
float MeadeCommandProcessor::onGetRemainingSafeTime()
{
    return _mount->checkRALimit();
}
float MeadeCommandProcessor::onGetTrackingSpeed()
{
    return _mount->getSpeed(TRACKING);
}
int MeadeCommandProcessor::onGetBacklashSteps()
{
    return _mount->getBacklashCorrection();
}
const char *MeadeCommandProcessor::onGetAutoHomingStates()
{
    _mountStatusScratch = _mount->getAutoHomingStates();
    return _mountStatusScratch.c_str();
}

oat::core::meade::ExtraAzAltPositions MeadeCommandProcessor::onGetAzAltPositions()
{
    oat::core::meade::ExtraAzAltPositions p;
    _mount->getAZALTPositions(p.az, p.alt);
    return p;
}

oat::core::meade::ExtraStepperCoords MeadeCommandProcessor::onGetTargetCoordinatePositions(float raCoord, float decCoord)
{
    oat::core::meade::ExtraStepperCoords pos;
    _mount->calculateStepperPositions(raCoord, decCoord, pos.raPos, pos.decPos);
    return pos;
}

const char *MeadeCommandProcessor::onGetStepperInfo()
{
    _mountStatusScratch = _mount->getStepperInfo();
    return _mountStatusScratch.c_str();
}
const char *MeadeCommandProcessor::onGetMountHardwareInfo()
{
    _mountStatusScratch = _mount->getMountHardwareInfo();
    return _mountStatusScratch.c_str();
}
const char *MeadeCommandProcessor::onGetLogBuffer()
{
    _mountStatusScratch = getLogBuffer();
    return _mountStatusScratch.c_str();
}
long MeadeCommandProcessor::onGetRaHomingOffset()
{
    return _mount->getHomingOffset(StepperAxis::RA_STEPS);
}
long MeadeCommandProcessor::onGetDecHomingOffset()
{
    return _mount->getHomingOffset(StepperAxis::DEC_STEPS);
}
bool MeadeCommandProcessor::onGetHemisphere()
{
    return inNorthernHemisphere;
}

oat::core::meade::ExtraHms MeadeCommandProcessor::onGetHourAngle()
{
    DayTime ha = _mount->calculateHa();
    oat::core::meade::ExtraHms t;
    t.hours   = ha.getHours();
    t.minutes = ha.getMinutes();
    t.seconds = ha.getSeconds();
    return t;
}

oat::core::meade::ExtraHms MeadeCommandProcessor::onGetLocalSiderealTime()
{
    DayTime lst = _mount->calculateLst();
    oat::core::meade::ExtraHms t;
    t.hours   = lst.getHours();
    t.minutes = lst.getMinutes();
    t.seconds = lst.getSeconds();
    return t;
}

const char *MeadeCommandProcessor::onGetNetworkStatus()
{
#if (WIFI_ENABLED == 1)
    _mountStatusScratch = wifiControl.getStatus();
    return _mountStatusScratch.c_str();
#else
    return "0,";
#endif
}

const char *MeadeCommandProcessor::onGetOtaState()
{
#if defined(ESP32) && defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) && defined(CONFIG_APP_ROLLBACK_ENABLE)
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    const char *name = "ERROR";
    if (esp_ota_get_state_partition(running, &state) == ESP_OK)
    {
        switch (state)
        {
            case ESP_OTA_IMG_NEW:
                name = "NEW";
                break;
            case ESP_OTA_IMG_PENDING_VERIFY:
                name = "PENDING_VERIFY";
                break;
            case ESP_OTA_IMG_VALID:
                name = "VALID";
                break;
            case ESP_OTA_IMG_INVALID:
                name = "INVALID";
                break;
            case ESP_OTA_IMG_ABORTED:
                name = "ABORTED";
                break;
            case ESP_OTA_IMG_UNDEFINED:
                name = "UNDEFINED";
                break;
        }
    }
    bool otaRunning = false;
    #if (WIFI_ENABLED == 1) && (WIFI_OTA_ENABLED == 1)
    otaRunning = isWifiOtaRunning();
    #endif
    _mountStatusScratch = String(running ? running->label : "unknown") + "," + name + "," + (otaRunning ? "1" : "0");
    return _mountStatusScratch.c_str();
#else
    return "UNSUPPORTED";
#endif
}

bool MeadeCommandProcessor::onConfirmOta()
{
#if defined(ESP32) && defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) && defined(CONFIG_APP_ROLLBACK_ENABLE)
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK)
    {
        return false;
    }
    if (state == ESP_OTA_IMG_VALID)
    {
        return true;
    }
    if ((state == ESP_OTA_IMG_PENDING_VERIFY || state == ESP_OTA_IMG_UNDEFINED) && esp_ota_mark_app_valid_cancel_rollback() == ESP_OK)
    {
        return true;
    }
#endif
    return false;
}

const char *MeadeCommandProcessor::onGetWifiSettings()
{
#if (WIFI_ENABLED == 1)
    _mountStatusScratch = wifiControl.getSettingsReply();
    return _mountStatusScratch.c_str();
#else
    return "UNSUPPORTED";
#endif
}

const char *MeadeCommandProcessor::onGetWifiNetwork(int slot)
{
#if (WIFI_ENABLED == 1)
    // "<ssidHex>,<keySet>"; the key itself is never returned.
    const oat::core::wifi::Network &network = wifiSettings.active().networks[slot];
    char ssidHex[2 * oat::core::wifi::MaxSsidLength + 1];
    oat::core::wifi::encodeHex(network.ssid, ssidHex, sizeof(ssidHex));
    _mountStatusScratch = String(ssidHex) + "," + (network.key[0] != '\0' ? "1" : "0");
    return _mountStatusScratch.c_str();
#else
    (void) slot;
    return "0";
#endif
}

bool MeadeCommandProcessor::onStageWifiMode(int mode)
{
#if (WIFI_ENABLED == 1)
    return wifiSettings.staging().stageMode(mode);
#else
    (void) mode;
    return false;
#endif
}

bool MeadeCommandProcessor::onStageWifiValue(oat::core::wifi::WifiField field, const char *value)
{
#if (WIFI_ENABLED == 1)
    return wifiSettings.staging().stageValue(field, value);
#else
    (void) field;
    (void) value;
    return false;
#endif
}

bool MeadeCommandProcessor::onStageWifiNetwork(int slot, oat::core::wifi::WifiField field, const char *value)
{
#if (WIFI_ENABLED == 1)
    return wifiSettings.staging().stageNetwork(slot, field, value);
#else
    (void) slot;
    (void) field;
    (void) value;
    return false;
#endif
}

bool MeadeCommandProcessor::onDeleteWifiNetwork(int slot)
{
#if (WIFI_ENABLED == 1)
    return wifiSettings.staging().stageDelete(slot);
#else
    (void) slot;
    return false;
#endif
}

bool MeadeCommandProcessor::onDiscardWifiSettings()
{
#if (WIFI_ENABLED == 1)
    wifiSettings.staging().reset();
    return true;
#else
    return false;
#endif
}

bool MeadeCommandProcessor::onStartWifiScan()
{
#if (WIFI_ENABLED == 1)
    return wifiControl.startNetworkScan();
#else
    return false;
#endif
}

const char *MeadeCommandProcessor::onGetWifiScanState()
{
#if (WIFI_ENABLED == 1)
    _mountStatusScratch = wifiControl.getScanState();
    return _mountStatusScratch.c_str();
#else
    return "NONE";
#endif
}

const char *MeadeCommandProcessor::onGetWifiScanEntry(int index)
{
#if (WIFI_ENABLED == 1)
    if (!wifiControl.getScanEntry(index, _mountStatusScratch))
    {
        return nullptr;
    }
    return _mountStatusScratch.c_str();
#else
    (void) index;
    return nullptr;
#endif
}

bool MeadeCommandProcessor::onApplyWifiSettings()
{
#if (WIFI_ENABLED == 1)
    // Applying restarts the board, so refuse during a slew or homing.
    if (_mount->isSlewingRAorDEC() || _mount->isFindingHome())
    {
        return false;
    }
    return wifiSettings.apply();
#else
    return false;
#endif
}

bool MeadeCommandProcessor::onClearWifiSettings()
{
#if (WIFI_ENABLED == 1)
    if (_mount->isSlewingRAorDEC() || _mount->isFindingHome())
    {
        return false;
    }
    return wifiSettings.clear();
#else
    return false;
#endif
}

void MeadeCommandProcessor::onSetRaStepsPerDegree(float v)
{
    _mount->setStepsPerDegree(RA_STEPS, v);
}
void MeadeCommandProcessor::onSetDecStepsPerDegree(float v)
{
    _mount->setStepsPerDegree(DEC_STEPS, v);
}
void MeadeCommandProcessor::onSetAzStepsPerDegree(float v)
{
    _mount->setStepsPerDegree(AZIMUTH_STEPS, v);
}
void MeadeCommandProcessor::onSetAltStepsPerDegree(float v)
{
    _mount->setStepsPerDegree(ALTITUDE_STEPS, v);
}

void MeadeCommandProcessor::onSetDecLimitLower(bool havePayload, float value)
{
    if (havePayload)
    {
        _mount->setDecLimitPosition(false, value);
    }
    else
    {
        _mount->setDecLimitPosition(false);
    }
}
void MeadeCommandProcessor::onSetDecLimitUpper(bool havePayload, float value)
{
    if (havePayload)
    {
        _mount->setDecLimitPosition(true, value);
    }
    else
    {
        _mount->setDecLimitPosition(true);
    }
}
void MeadeCommandProcessor::onClearDecLimitLower()
{
    _mount->clearDecLimitPosition(false);
}
void MeadeCommandProcessor::onClearDecLimitUpper()
{
    _mount->clearDecLimitPosition(true);
}
void MeadeCommandProcessor::onSetTrackingSpeedCalibration(float v)
{
    _mount->setSpeedCalibration(v, true);
}
void MeadeCommandProcessor::onSetTrackingStepperPosition(long v)
{
    _mount->setTrackingStepperPos(v);
}
void MeadeCommandProcessor::onSetManualSlewMode(bool enable)
{
    _mount->setManualSlewMode(enable);
}
void MeadeCommandProcessor::onSetRaManualSpeed(float v)
{
    _mount->setSpeed(RA_STEPS, v);
}
void MeadeCommandProcessor::onSetDecManualSpeed(float v)
{
    _mount->setSpeed(DEC_STEPS, v);
}
void MeadeCommandProcessor::onSetBacklashCorrection(int v)
{
    _mount->setBacklashCorrection(v);
}
void MeadeCommandProcessor::onSetRaHomingOffset(long v)
{
    _mount->setHomingOffset(StepperAxis::RA_STEPS, static_cast<int>(v));
}
void MeadeCommandProcessor::onSetDecHomingOffset(long v)
{
    _mount->setHomingOffset(StepperAxis::DEC_STEPS, static_cast<int>(v));
}

bool MeadeCommandProcessor::onLevelIsAvailable()
{
#if USE_GYRO_LEVEL == 1
    return true;
#else
    return false;
#endif
}

oat::core::meade::ExtraPitchRoll MeadeCommandProcessor::onLevelGetReferenceAngles()
{
    oat::core::meade::ExtraPitchRoll pr;
#if USE_GYRO_LEVEL == 1
    pr.pitch = _mount->getPitchCalibrationAngle();
    pr.roll  = _mount->getRollCalibrationAngle();
#endif
    return pr;
}

oat::core::meade::ExtraPitchRoll MeadeCommandProcessor::onLevelGetCurrentAngles()
{
    oat::core::meade::ExtraPitchRoll pr;
#if USE_GYRO_LEVEL == 1
    auto angles = Gyro::getCurrentAngles();
    pr.pitch    = angles.pitchAngle;
    pr.roll     = angles.rollAngle;
#endif
    return pr;
}

float MeadeCommandProcessor::onLevelGetTemperature()
{
#if USE_GYRO_LEVEL == 1
    return Gyro::getCurrentTemperature();
#else
    return 0.0f;
#endif
}

void MeadeCommandProcessor::onLevelSetReferencePitch(float v)
{
#if USE_GYRO_LEVEL == 1
    _mount->setPitchCalibrationAngle(v);
#else
    (void) v;
#endif
}
void MeadeCommandProcessor::onLevelSetReferenceRoll(float v)
{
#if USE_GYRO_LEVEL == 1
    _mount->setRollCalibrationAngle(v);
#else
    (void) v;
#endif
}
void MeadeCommandProcessor::onLevelStartup()
{
#if USE_GYRO_LEVEL == 1
    Gyro::startup();
#endif
}
void MeadeCommandProcessor::onLevelShutdown()
{
#if USE_GYRO_LEVEL == 1
    Gyro::shutdown();
#endif
}

/////////////////////////////
// QUIT
/////////////////////////////
void MeadeCommandProcessor::onStopAll()
{
    // :Q# stops all motors but remains in Control mode.
    _mount->stopSlewing(ALL_DIRECTIONS | TRACKING);
    _mount->stopSlewing(AZIMUTH_STEPS);
    _mount->stopSlewing(ALTITUDE_STEPS);
    _mount->stopSlewing(FOCUS_STEPS);
    _mount->waitUntilAllStopped();
}

void MeadeCommandProcessor::onStopDirectionalAll()
{
    _mount->stopSlewing(ALL_DIRECTIONS);
}

void MeadeCommandProcessor::onStopEast()
{
    _mount->stopSlewing(EAST);
}

void MeadeCommandProcessor::onStopWest()
{
    _mount->stopSlewing(WEST);
}

void MeadeCommandProcessor::onStopNorth()
{
    _mount->stopSlewing(NORTH);
}

void MeadeCommandProcessor::onStopSouth()
{
    _mount->stopSlewing(SOUTH);
}

void MeadeCommandProcessor::onQuitControlMode()
{
    // :Qq# does not stop motors, just leaves Control mode.
    inSerialControl = false;
    _lcdMenu->setCursor(0, 0);
    _lcdMenu->updateDisplay();
}

/////////////////////////////
// Set Slew Rates
/////////////////////////////
/////////////////////////////
// FOCUS COMMANDS
/////////////////////////////
void MeadeCommandProcessor::onFocusContinuousIn()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus focusContinuousMove IN");
    _mount->focusContinuousMove(FOCUS_BACKWARD);
#endif
}

void MeadeCommandProcessor::onFocusContinuousOut()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus focusContinuousMove OUT");
    _mount->focusContinuousMove(FOCUS_FORWARD);
#endif
}

void MeadeCommandProcessor::onFocusMoveBy(long steps)
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus move by %l steps", steps);
    _mount->focusMoveBy(steps);
#else
    (void) steps;
#endif
}

void MeadeCommandProcessor::onFocusSetSpeedByRate(int rate)
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus setSpeed %d", rate);
    _mount->focusSetSpeedByRate(rate);
#else
    (void) rate;
#endif
}

void MeadeCommandProcessor::onFocusStop()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus stop");
    _mount->focusStop();
#endif
}

long MeadeCommandProcessor::onFocusGetPosition()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus get stepperPosition");
    return _mount->focusGetStepperPosition();
#else
    return 0L;
#endif
}

bool MeadeCommandProcessor::onFocusIsAvailable()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    return true;
#else
    return false;
#endif
}

void MeadeCommandProcessor::onFocusSetPosition(long steps)
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus set stepperPosition %d", steps);
    _mount->focusSetStepperPosition(steps);
#else
    (void) steps;
#endif
}

bool MeadeCommandProcessor::onFocusGetState()
{
#if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Focus isRunningFocus");
    return _mount->isRunningFocus();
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
byte toMountDirection(oat::core::meade::MoveDirection dir)
{
    switch (dir)
    {
        case oat::core::meade::MoveDirection::North:
            return NORTH;
        case oat::core::meade::MoveDirection::South:
            return SOUTH;
        case oat::core::meade::MoveDirection::West:
            return WEST;
        case oat::core::meade::MoveDirection::East:
        default:
            return EAST;
    }
}
}  // namespace

void MeadeCommandProcessor::onStartSlewToTarget()
{
    _mount->startSlewingToTarget();
}

void MeadeCommandProcessor::onTrackingOn()
{
    _mount->startSlewing(TRACKING);
}

void MeadeCommandProcessor::onTrackingOff()
{
    _mount->stopSlewing(TRACKING);
}

void MeadeCommandProcessor::onGuidePulse(oat::core::meade::MoveDirection dir, int durationMs)
{
    _mount->guidePulse(toMountDirection(dir), durationMs);
}

void MeadeCommandProcessor::onMoveAzAltHome()
{
    LOG(DEBUG_MEADE, "[MEADE]: Move AZ and ALT to home");
    _mount->moveAZALTToHome();
}

void MeadeCommandProcessor::onMoveAzimuth(float arcMinutes)
{
#if (AZ_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Move AZ by %f arcmins", arcMinutes);
    _mount->moveBy(AZIMUTH_STEPS, arcMinutes);
#else
    (void) arcMinutes;
#endif
}

void MeadeCommandProcessor::onMoveAltitude(float arcMinutes)
{
#if (ALT_STEPPER_TYPE != STEPPER_TYPE_NONE)
    LOG(DEBUG_MEADE, "[MEADE]: Move ALT by %f arcmins", arcMinutes);
    _mount->moveBy(ALTITUDE_STEPS, arcMinutes);
#else
    (void) arcMinutes;
#endif
}

void MeadeCommandProcessor::onSlewEast()
{
    _mount->startSlewing(EAST);
}

void MeadeCommandProcessor::onSlewWest()
{
    _mount->startSlewing(WEST);
}

void MeadeCommandProcessor::onSlewNorth()
{
    _mount->startSlewing(NORTH);
}

void MeadeCommandProcessor::onSlewSouth()
{
    _mount->startSlewing(SOUTH);
}

void MeadeCommandProcessor::onMoveStepper(oat::core::meade::MovementAxis axis, long steps)
{
    LOG(DEBUG_MEADE, "[MEADE]: MoveStepper: %l steps on axis %d", steps, static_cast<int>(axis));
    switch (axis)
    {
        case oat::core::meade::MovementAxis::Ra:
            _mount->moveStepperBy(RA_STEPS, steps);
            break;
        case oat::core::meade::MovementAxis::Dec:
            _mount->moveStepperBy(DEC_STEPS, steps);
            break;
        case oat::core::meade::MovementAxis::Azimuth:
            _mount->moveStepperBy(AZIMUTH_STEPS, steps);
            break;
        case oat::core::meade::MovementAxis::Altitude:
            _mount->moveStepperBy(ALTITUDE_STEPS, steps);
            break;
        case oat::core::meade::MovementAxis::Focus:
            _mount->moveStepperBy(FOCUS_STEPS, steps);
            break;
    }
}

bool MeadeCommandProcessor::onHomeRa(int direction, const char *distancePayload)
{
#if USE_HALL_SENSOR_RA_AUTOHOME == 1
    int distance = RA_HOMING_SENSOR_SEARCH_DEGREES;
    if (distancePayload != nullptr && distancePayload[0] != '\0')
    {
        distance = clamp(static_cast<int>(strtol(distancePayload, nullptr, 10)), 5, 75);
        LOG(DEBUG_MEADE, "[MEADE]: RA AutoHome by %dh", distance);
    }
    return _mount->findHomeByHallSensor(StepperAxis::RA_STEPS, direction, distance);
#else
    (void) direction;
    (void) distancePayload;
    return false;
#endif
}

bool MeadeCommandProcessor::onHomeDec(int direction, const char *distancePayload)
{
#if USE_HALL_SENSOR_DEC_AUTOHOME == 1
    int distance = DEC_HOMING_SENSOR_SEARCH_DEGREES;
    if (distancePayload != nullptr && distancePayload[0] != '\0')
    {
        distance = clamp(static_cast<int>(strtol(distancePayload, nullptr, 10)), 5, 75);
        LOG(DEBUG_MEADE, "[MEADE]: DEC AutoHome by %dh", distance);
    }
    return _mount->findHomeByHallSensor(StepperAxis::DEC_STEPS, direction, distance);
#else
    (void) direction;
    (void) distancePayload;
    return false;
#endif
}

const char *MeadeCommandProcessor::processCommand(String inCmd)
{
    LOG(DEBUG_MEADE,
        "[MEADE]: Received command   '%s'",
        oat::core::wifi::isSecretCommand(inCmd.c_str()) ? "<Wi-Fi key command>" : inCmd.c_str());
    _mount->commandReceived();
    meade::dispatchMeadeCommand(_response, inCmd.c_str(), *this);
    return _response.c_str();
}
