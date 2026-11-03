#include "MountReadout.hpp"

#include "ConfigBuilder.hpp"
#include "adapters/DayTimeText.hpp"
#include "HomingRunner.hpp"
#include "ports/ILogger.hpp"
#include "core/CoordinateFormatter.hpp"
#include "core/CoordinateRead.hpp"
#include "core/CoordinateText.hpp"
#include "core/CoordinateMath.hpp"
#include "core/ActivityState.hpp"
#include "adapters/meade/MountStatusReport.hpp"
#include "core/SlewProgressReport.hpp"
#include "core/SiderealClock.hpp"
#include "ports/IClock.hpp"

// slewStatus()
#define SLEWING_DEC      B00000010
#define SLEWING_RA       B00000001
#define SLEWING_BOTH     B00000011
#define SLEWING_TRACKING B00001000
#define NOT_SLEWING      B00000000
#define SLEW_MASK_ANY    B1111

namespace oat
{
namespace app
{
MountReadout::MountReadout(AxisBank &axes,
                           oat::core::MountCoordinator &coordinator,
                           oat::core::MountRuntimeSettings &settings,
                           const oat::core::MountConfig &config,
                           oat::core::SiteTime &siteTime,
                           oat::types::DayTime &targetRa,
                           oat::types::Declination &targetDec,
                           float &zeroPosDec,
                           oat::ports::IClock &clock,
                           oat::ports::ILogger &logger,
                           long &commandsReceived,
                           bool &bootComplete,
                           RaLimitQuery raLimit)
    : _axes(axes), _coordinator(coordinator), _settings(settings), _config(config), _siteTime(siteTime), _targetRa(targetRa),
      _targetDec(targetDec), _zeroPosDec(zeroPosDec), _clock(clock), _logger(logger), _commandsReceived(commandsReceived),
      _bootComplete(bootComplete), _raLimit(raLimit)
{
}

long MountReadout::getNumCommandsReceived()
{
    return _commandsReceived;
}

float MountReadout::checkRALimit()
{
    return _raLimit.valid() ? _raLimit.hoursToLimit(_raLimit.context) : 0.0f;
}

const char *MountReadout::panelStatusText()
{
    _infoStatusScratch = getStatusStateString();
    return _infoStatusScratch.c_str();
}

const char *MountReadout::getStepperInfo()
{
    String ret = "";

#if RA_DRIVER_TYPE == DRIVER_TYPE_TMC2209_UART
    ret += "TU";
#elif RA_DRIVER_TYPE == DRIVER_TYPE_TMC2209_STANDALONE
    ret += "TS";
#elif RA_DRIVER_TYPE == DRIVER_TYPE_A4988_GENERIC
    ret += "A";
#else
    ret += "?";
#endif

    ret += ",";
    ret += String(_config.raSlewMicrosteps);
    ret += ",";
    ret += String(_config.raTrackingMicrosteps());

    ret += "|";

#if DEC_DRIVER_TYPE == DRIVER_TYPE_TMC2209_UART
    ret += "TU";
#elif DEC_DRIVER_TYPE == DRIVER_TYPE_TMC2209_STANDALONE
    ret += "TS";
#elif DEC_DRIVER_TYPE == DRIVER_TYPE_A4988_GENERIC
    ret += "A";
#else
    ret += "?";
#endif

    ret += ",";
    ret += String(_config.decSlewMicrosteps);
    ret += ",";
    ret += String(_config.decGuidingMicrosteps());

    ret += "|";

    _readoutScratch = ret;
    return _readoutScratch.c_str();
}

const char *MountReadout::getMountHardwareInfo()
{
    const oat::core::AxisMechanicsConfig mechanics = buildAxisMechanicsConfig();
    String ret                                = F("Unknown,");
#if defined(ESP32)
    ret = F("ESP32,");
#elif defined(__AVR_ATmega2560__)
    ret = F("Mega,");
#elif defined(ARDUINO_ARCH_RP2040)
    ret = F("RP2040,");
#endif

    ret += F("NEMA|");

    ret += String(mechanics.raPulleyTeeth) + "|";
    ret += String(mechanics.raStepperSpr) + ",";

    ret += F("NEMA|");

    ret += String(mechanics.decPulleyTeeth) + "|";
    ret += String(mechanics.decStepperSpr) + ",";

#if USE_GPS == 1
    ret += F("GPS,");
#else
    ret += F("NO_GPS,");
#endif

#if (AZ_STEPPER_TYPE != STEPPER_TYPE_NONE) && (ALT_STEPPER_TYPE != STEPPER_TYPE_NONE)
    ret += F("AUTO_AZ_ALT,");
#elif (AZ_STEPPER_TYPE != STEPPER_TYPE_NONE)
    ret += F("AUTO_AZ,");
#elif (ALT_STEPPER_TYPE != STEPPER_TYPE_NONE)
    ret += F("AUTO_ALT,");
#else
    ret += F("NO_AZ_ALT,");
#endif

#if USE_GYRO_LEVEL == 1
    ret += F("GYRO,");
#else
    ret += F("NO_GYRO,");
#endif

#if DISPLAY_TYPE == DISPLAY_TYPE_NONE
    ret += F("NO_LCD,");
#elif DISPLAY_TYPE == DISPLAY_TYPE_LCD_KEYPAD
    ret += F("LCD_KEYPAD,");
#elif DISPLAY_TYPE == DISPLAY_TYPE_LCD_KEYPAD_I2C_MCP23008
    ret += F("LCD_I2C_MCP23008,");
#elif DISPLAY_TYPE == DISPLAY_TYPE_LCD_KEYPAD_I2C_MCP23017
    ret += F("LCD_I2C_MCP23017,");
#elif DISPLAY_TYPE == DISPLAY_TYPE_LCD_JOY_I2C_SSD1306
    ret += F("LCD_JOY_I2C_SSD1306,");
#endif

#if INFO_DISPLAY_TYPE == DISPLAY_TYPE_NONE
    ret += F("NO_INFO_DISP,");
#elif INFO_DISPLAY_TYPE == INFO_DISPLAY_TYPE_I2C_SSD1306_128x64
    ret += F("INFO_I2C_SSD1306_128x64,");
    // To add new display types, format this string in the same way: INFO_<interface>_<chip>_<resolution>
#else
    ret += F("INFO_UNKNOWN,");
#endif

#if FOCUS_STEPPER_TYPE == STEPPER_TYPE_NONE
    ret += F("NO_FOC,");
#else
    ret += F("FOC,");
#endif

#if USE_HALL_SENSOR_RA_AUTOHOME == 1
    ret += F("HSAH,");
#else
    ret += F("NO_HSAH,");
#endif
#if USE_HALL_SENSOR_DEC_AUTOHOME == 1
    ret += F("HSAV,");
#else
    ret += F("NO_HSAV,");
#endif

#if (USE_RA_END_SWITCH == 1) || (USE_DEC_END_SWITCH == 1)
    ret += F("ENDSW");
    #if (USE_RA_END_SWITCH == 1)
    ret += F("_RA");
    #endif
    #if (USE_DEC_END_SWITCH == 1)
    ret += F("_DEC");
    #endif
    ret += F(",");
#else
    ret += F("NO_ENDSW,");
#endif

    _readoutScratch = ret;
    return _readoutScratch.c_str();
}

oat::types::DayTime MountReadout::currentRA() const
{
    // The arithmetic lives in core::currentRa; this gathers the six numbers it needs.
    oat::core::PositionFacts facts;
    facts.raSteps           = _axes.ra()->currentPosition();
    facts.decSteps          = _axes.dec()->currentPosition();
    facts.raStepsPerDegree  = _settings.stepsPerDegree(oat::ports::RA_STEPS);
    facts.decStepsPerDegree = _settings.stepsPerDegree(oat::ports::DEC_STEPS);
    facts.zeroPosRaHours    = oat::types::DayTime(_siteTime.raZeroPoint()).getTotalHours();
    facts.zeroPosDecDegrees = _zeroPosDec;
    return oat::core::currentRa(facts);
}

oat::types::Declination MountReadout::currentDEC() const
{
    // u-steps / u-steps/deg = deg; the arithmetic lives in core::currentDec.
    oat::core::PositionFacts facts;
    facts.raSteps           = _axes.ra()->currentPosition();
    facts.decSteps          = _axes.dec()->currentPosition();
    facts.raStepsPerDegree  = _settings.stepsPerDegree(oat::ports::RA_STEPS);
    facts.decStepsPerDegree = _settings.stepsPerDegree(oat::ports::DEC_STEPS);
    facts.zeroPosRaHours    = oat::types::DayTime(_siteTime.raZeroPoint()).getTotalHours();
    facts.zeroPosDecDegrees = _zeroPosDec;
    return oat::core::currentDec(facts);
}

bool MountReadout::isAxisRunning(oat::ports::StepperAxis axis)
{
    switch (axis)
    {
        case oat::ports::RA_STEPS:
            return _axes.ra()->isRunning();
        case oat::ports::DEC_STEPS:
            return _axes.dec()->isRunning();
            if (kHasAltStepper)
            {
                case oat::ports::ALTITUDE_STEPS:
                    return _axes.alt()->isRunning();
            }
            if (kHasAzStepper)
            {
                case oat::ports::AZIMUTH_STEPS:
                    return _axes.az()->isRunning();
            }
            if (kHasFocusStepper)
            {
                case oat::ports::FOCUS_STEPS:
                    return _axes.focus()->isRunning();
            }
        default:
            break;
    }
    return false;
}

String MountReadout::getStatusStateString()
{
    // The precedence lives in core::classifyActivity; the words stay here as flash literals,
    // because on AVR a plain literal is copied into SRAM.
    switch (oat::core::classifyActivity(_coordinator.state(),
                                   isFindingHome(),
                                   isGuiding(),
                                   _axes.ra()->isRunning() || _axes.dec()->isRunning(),
                                   _coordinator.state().test(STATUS_TRACKING)))
    {
        case oat::core::ActivityState::Parked:
            return F("Parked");
        case oat::core::ActivityState::Parking:
            return F("Parking");
        case oat::core::ActivityState::Homing:
            return F("Homing");
        case oat::core::ActivityState::Guiding:
            return F("Guiding");
        case oat::core::ActivityState::SlewToTarget:
            return F("SlewToTarget");
        case oat::core::ActivityState::FreeSlew:
            return F("FreeSlew");
        case oat::core::ActivityState::ManualSlew:
            return F("ManualSlew");
        case oat::core::ActivityState::Tracking:
            return F("Tracking");
        case oat::core::ActivityState::Unknown:
            return String();
        case oat::core::ActivityState::Idle:
        default:
            return F("Idle");
    }
}

const char *MountReadout::getStatusString()
{
    // The field order lives in adapters::meade; this gathers the facts and keeps the buffer.
    const bool trackingAxis = _coordinator.state().test(STATUS_TRACKING);
    const bool raRunning    = _axes.ra()->isRunning();
    const bool decRunning   = _axes.dec()->isRunning();

    oat::adapters::meade::MountStatusFacts facts {};
    _infoStatusScratch = getStatusStateString();
    facts.activity     = _infoStatusScratch.c_str();

    // The RA/DEC glyphs only appear while a slew is in flight, as before.
    const bool slewing          = _coordinator.state().test(STATUS_SLEWING);
    facts.raRunning             = slewing && raRunning;
    facts.decRunning            = slewing && decRunning;
    facts.trackingAxisRunning   = slewing && trackingAxis;
    facts.raTargetBelowCurrent  = _axes.ra()->targetPosition() < _axes.ra()->currentPosition();
    facts.decTargetBelowCurrent = _axes.dec()->targetPosition() < _axes.dec()->currentPosition();
    facts.trackingOnly          = isSlewingTRK() && !slewing;

    if (kHasAzStepper)
    {
        facts.azRunning            = _axes.az()->isRunning();
        facts.azTargetBelowCurrent = _axes.az()->targetPosition() < _axes.az()->currentPosition();
    }
    if (kHasAltStepper)
    {
        facts.altRunning            = _axes.alt()->isRunning();
        facts.altTargetBelowCurrent = _axes.alt()->targetPosition() < _axes.alt()->currentPosition();
    }
    if (kHasFocusStepper)
    {
        facts.focusRunning            = _axes.focus()->isRunning();
        facts.focusTargetBelowCurrent = _axes.focus()->targetPosition() < _axes.focus()->currentPosition();
        facts.hasFocus                = true;
        facts.focusSteps              = _axes.focus()->currentPosition();
    }

    facts.raSteps  = _axes.ra()->currentPosition();
    facts.decSteps = _axes.dec()->currentPosition();
    facts.trkSteps = _axes.tracking()->currentPosition();
    facts.raText   = raText(COMPACT_STRING | CURRENT_STRING);
    facts.decText  = decText(COMPACT_STRING | CURRENT_STRING);

    char buffer[160] = {0};
    if (!oat::adapters::meade::formatMountStatus(buffer, sizeof(buffer), facts))
    {
        // The readout the host already has is better than a truncated line.
        return _readoutScratch.c_str();
    }

    _readoutScratch = buffer;
    return _readoutScratch.c_str();
}

byte MountReadout::slewStatus() const
{
    if (_coordinator.state().isParked())
    {
        return NOT_SLEWING;
    }
    if (isGuiding())
    {
        return NOT_SLEWING;
    }
    byte slewState = _axes.ra()->isRunning() ? SLEWING_RA : NOT_SLEWING;
    slewState |= _axes.dec()->isRunning() ? SLEWING_DEC : NOT_SLEWING;

    slewState |= _coordinator.state().test(STATUS_TRACKING) ? SLEWING_TRACKING : NOT_SLEWING;
    return slewState;
}

bool MountReadout::isGuiding() const
{
    return _coordinator.state().test(STATUS_GUIDE_PULSE);
}

bool MountReadout::isSlewingTRK() const
{
    return (slewStatus() & SLEWING_TRACKING) != 0;
}

bool MountReadout::isFindingHome() const
{
    return _coordinator.state().test(STATUS_FINDING_HOME);
}

const char *MountReadout::getAutoHomingStates() const
{
    String state = homingStateText(kHasRaHoming && (_axes.raHoming() != nullptr), _axes.raHoming());
    state += "|";
    state += homingStateText(kHasDecHoming && (_axes.decHoming() != nullptr), _axes.decHoming());
    _readoutScratch = state;
    return _readoutScratch.c_str();
}

String MountReadout::homingStateText(bool present, const HallSensorHoming *sensor) const
{
    if (!present)
    {
        return String();
    }
    if (!sensor->isIdleOrComplete())
    {
        return sensor->getHomingState(sensor->getHomingState());
    }
    return sensor->getLastResult();
}

const char *MountReadout::raText(uint8_t type, uint8_t active)
{
    oat::types::DayTime ra;
    if ((type & TARGET_STRING) == TARGET_STRING)
    {
        ra = _targetRa;
    }
    else
    {
        ra = currentRA();
    }

    const oat::core::CoordinateFormat format = oat::core::coordinateFormat(type);
    oat::core::formatRA(scratchBuffer, sizeof(scratchBuffer), ra, oat::core::raFormat(format));
    if (format == oat::core::CoordinateFormat::LcdMenu)
    {
        oat::core::insertLcdMenuCursor(scratchBuffer, active, /*hasSignColumn=*/false);
    }
    return scratchBuffer;
}

const char *MountReadout::decText(uint8_t type, uint8_t active)
{
    oat::types::Declination dec;
    if ((type & TARGET_STRING) == TARGET_STRING)
    {
        dec = _targetDec;
    }
    else
    {
        dec = oat::types::Declination(currentDEC());
    }

    const oat::core::CoordinateFormat format = oat::core::coordinateFormat(type);
    oat::core::formatDEC(scratchBuffer, dec, oat::core::decFormat(format));

    if (format == oat::core::CoordinateFormat::LcdMenu)
    {
        oat::core::insertLcdMenuCursor(scratchBuffer, active, /*hasSignColumn=*/true);
    }

    return scratchBuffer;
}

oat::ports::InfoDisplayActivity MountReadout::activity()
{
    return oat::ports::InfoDisplayActivity {isAxisRunning(oat::ports::RA_STEPS), isAxisRunning(oat::ports::DEC_STEPS)};
}

bool MountReadout::getStepperProgress(int &raPercentage, int &decPercentage)
{
    // The rules live in core::SlewProgressReport; this gathers the four numbers it needs.
    const oat::core::SlewProgress progress = oat::core::SlewProgressReport::evaluate(
        _coordinator.slew().totalRaSteps(), _coordinator.slew().totalDecSteps(), _axes.ra()->distanceToGo(), _axes.dec()->distanceToGo());
    raPercentage  = progress.raPercent;
    decPercentage = progress.decPercent;
    return progress.inProgress;
}

float MountReadout::getStepsPerDegree(oat::ports::StepperAxis which)
{
    if (which == oat::ports::RA_STEPS)
    {
        return _settings.stepsPerDegree(oat::ports::RA_STEPS);  // u-steps/degree
    }
    if (which == oat::ports::DEC_STEPS)
    {
        return _settings.stepsPerDegree(oat::ports::DEC_STEPS);  // u-steps/degree
    }
    if (which == oat::ports::AZIMUTH_STEPS)
    {
        return kHasAzStepper ? _axes.azStepsPerDegree() : 1;  // u-steps/degree
    }
    if (which == oat::ports::ALTITUDE_STEPS)
    {
        return kHasAltStepper ? _axes.altStepsPerDegree() : 1;  // u-steps/degree
    }

    return 0;
}

bool MountReadout::isRunningAZ() const
{
    return kHasAzStepper && _axes.az()->isRunning();
}

bool MountReadout::isRunningALT() const
{
    return kHasAltStepper && _axes.alt()->isRunning();
}

long MountReadout::getCurrentStepperPosition(int direction)
{
    if (direction & TRACKING)
    {
        return _axes.tracking()->currentPosition();
    }
    if (direction & (NORTH | SOUTH))
    {
        return _axes.dec()->currentPosition();
    }
    if (direction & (EAST | WEST))
    {
        return _axes.ra()->currentPosition();
    }
    return 0;
}

long MountReadout::getCurrentStepperPosition(oat::ports::StepperAxis axis)
{
    if (axis == oat::ports::StepperAxis::DEC_STEPS)
    {
        return _axes.dec()->currentPosition();
    }
    if (axis == oat::ports::StepperAxis::RA_STEPS)
    {
        return _axes.ra()->currentPosition();
    }
    if (axis == oat::ports::StepperAxis::FOCUS_STEPS)
    {
        if (kHasFocusStepper)
        {
            return _axes.focus()->currentPosition();
        }
    }
    if (axis == oat::ports::StepperAxis::ALTITUDE_STEPS)
    {
        if (kHasAltStepper)
        {
            return _axes.alt()->currentPosition();
        }
    }
    if (axis == oat::ports::StepperAxis::AZIMUTH_STEPS)
    {
        if (kHasAzStepper)
        {
            return _axes.az()->currentPosition();
        }
    }
    return 0;
}

void MountReadout::fillInfoDisplayState(oat::ports::InfoDisplayState &state)
{
    state.raSteps           = getCurrentStepperPosition(oat::ports::StepperAxis::RA_STEPS);
    state.decSteps          = getCurrentStepperPosition(oat::ports::StepperAxis::DEC_STEPS);
    state.trkSteps          = getCurrentStepperPosition(TRACKING);
    state.raStepsPerDegree  = getStepsPerDegree(oat::ports::StepperAxis::RA_STEPS);
    state.decStepsPerDegree = getStepsPerDegree(oat::ports::StepperAxis::DEC_STEPS);

    state.raRunning  = isAxisRunning(oat::ports::RA_STEPS);
    state.decRunning = isAxisRunning(oat::ports::DEC_STEPS);
    state.altRunning = isRunningALT();
    state.azRunning  = isRunningAZ();
    state.trkRunning = isSlewingTRK();
    state.guiding    = isGuiding();

    state.tracking = _coordinator.state().test(STATUS_TRACKING);
    state.slewing  = _coordinator.state().test(STATUS_SLEWING);
    state.parked   = _coordinator.state().isParked();

    state.commandsReceived = _commandsReceived;

    state.progressActive = getStepperProgress(state.raProgressPercent, state.decProgressPercent);

    state.latitudeHours  = _siteTime.latitude().getTotalHours();
    state.longitudeHours = _siteTime.longitude().getTotalHours();
    state.hoursToLimit   = checkRALimit();
    state.lst            = calculateLst();

    // The panel's coordinate text is the LCD shape the renderer drew before, produced here so the
    // renderer needs no formatter and no mount. Both reads share one scratch buffer, so each result
    // is copied into `state` before the next call overwrites it.
    snprintf(state.raText, sizeof(state.raText), "%s", raText(LCD_STRING | CURRENT_STRING));
    snprintf(state.decText, sizeof(state.decText), "%s", decText(LCD_STRING | CURRENT_STRING));

    // The status line outlives this call because it is copied into the scratch above.
    state.statusText = panelStatusText();
}

oat::types::DayTime MountReadout::calculateLst()
{
    return _siteTime.lstAt(_clock.now());
}

const oat::types::DayTime MountReadout::HA() const
{
    const oat::core::SiteConfig site = buildSiteConfig();
    oat::types::DayTime ha           = oat::types::DayTime(_siteTime.lst());
    ha.subtractTime(oat::types::DayTime(site.polarisRaHour, site.polarisRaMinute, site.polarisRaSecond));
    return ha;
}

oat::types::DayTime &MountReadout::targetRA()
{
    return _targetRa;
}

oat::types::Declination &MountReadout::targetDEC()
{
    return _targetDec;
}

void MountReadout::commandReceived()
{
    _commandsReceived++;
}

bool MountReadout::isSlewingIdle() const
{
    if (isParking())
        return false;
    return (slewStatus() & (SLEWING_DEC | SLEWING_RA)) == 0;
}

bool MountReadout::isParking() const
{
    return _coordinator.parking().isParking();
}

bool MountReadout::isBootComplete()
{
    return _bootComplete;
}

bool MountReadout::isNorthernHemisphere() const
{
    return _coordinator.state().isNorthernHemisphere();
}

void MountReadout::calculateStepperPositions(float raCoord, float decCoord, long &raPos, long &decPos)
{
    const oat::types::DayTime savedRA      = _targetRa;
    const oat::types::Declination savedDec = _targetDec;
    _targetRa                         = oat::types::DayTime(raCoord);
    _targetDec                        = oat::adapters::decFromCelestialArcSeconds(decCoord * 3600.0f, isNorthernHemisphere());
    calculateRAandDECSteppers(raPos, decPos);
    _targetRa  = savedRA;
    _targetDec = savedDec;
}

void MountReadout::calculateRAandDECSteppers(long &targetRASteps, long &targetDECSteps, long pSolutions[6]) const
{
    OAT_LOG(&_logger,
            DEBUG_COORD_CALC,
            "[MOUNT]: CalcSteppersPre: Current : RA: %s, DEC: %s",
            oat::adapters::formatDayTime(currentRA()),
            oat::adapters::formatDeclination(currentDEC(), isNorthernHemisphere()));
    OAT_LOG(&_logger,
            DEBUG_COORD_CALC,
            "[MOUNT]: CalcSteppersPre: Target  : RA: %s, DEC: %s",
            oat::adapters::formatDayTime(_targetRa),
            oat::adapters::formatDeclination(_targetDec, isNorthernHemisphere()));
    OAT_LOG(&_logger, DEBUG_COORD_CALC, "[MOUNT]: CalcSteppersPre: ZeroRA  : %s", oat::adapters::formatDayTime(_siteTime.raZeroPoint()));
    OAT_LOG(&_logger, DEBUG_COORD_CALC, "[MOUNT]: CalcSteppersPre: ZeroDEC : %f", _zeroPosDec);
    OAT_LOG(&_logger,
            DEBUG_COORD_CALC,
            "[MOUNT]: CalcSteppersPre: Stepper: RA: %ld, DEC: %ld, TRK: %ld",
            _axes.ra()->currentPosition(),
            _axes.dec()->currentPosition(),
            _axes.tracking()->currentPosition());
    oat::types::DayTime raTarget      = _targetRa;
    oat::types::Declination decTarget = _targetDec;

    // Calculate how far from the home position this new target is.
    raTarget.subtractTime(oat::types::DayTime(_siteTime.raZeroPoint()));
    OAT_LOG(&_logger,
            DEBUG_COORD_CALC,
            "[MOUNT]: CalcSteppersIn: Adjust RA by ZeroPosRA. New Target RA: %s, DEC: %s",
            oat::adapters::formatDayTime(raTarget),
            oat::adapters::formatDeclination(_targetDec, isNorthernHemisphere()));

    // Total hours of tracking-to-date
    const float trackedHours = getTrackedHours();
    OAT_LOG(&_logger,
            DEBUG_COORD_CALC,
            "[MOUNT]: CalcSteppersIn: Tracked time is %ld steps (%f h).",
            _axes.tracking()->currentPosition(),
            trackedHours);

    const oat::core::LimitConfig limits = buildLimitConfig();

    oat::core::SlewGeometryFacts facts;
    facts.targetRaHours      = _targetRa.getTotalHours();
    facts.targetDecDegrees   = decTarget.getTotalDegrees();
    facts.zeroPosRaHours     = oat::types::DayTime(_siteTime.raZeroPoint()).getTotalHours();
    facts.zeroPosDecDegrees  = _zeroPosDec;
    facts.trackedHours       = trackedHours;
    facts.raStepsPerDegree   = _settings.stepsPerDegree(oat::ports::RA_STEPS);
    facts.decStepsPerDegree  = _settings.stepsPerDegree(oat::ports::DEC_STEPS);
    facts.raLimitLeftHours   = limits.raLimitLeftHours;
    facts.raLimitRightHours  = limits.raLimitRightHours;
    facts.northernHemisphere = isNorthernHemisphere();

    const oat::core::SlewGeometry geometry = oat::core::buildSlewGeometry(facts);

    if (!isNorthernHemisphere())
    {
        OAT_LOG(&_logger, DEBUG_COORD_CALC, "[MOUNT]: CalcSteppersIn: moveDEC inverted for southern Hemisphere => %f", geometry.moveDEC);
    }

    OAT_LOG(&_logger,
            DEBUG_COORD_CALC,
            "[MOUNT]: CalcSteppersIn: Target hrs pos RA: Delta:%f (moveRA: %f), DEC: %s (moveDEC: %f)",
            geometry.homeTargetDeltaRA,
            geometry.moveRA,
            oat::adapters::formatDeclination(decTarget, isNorthernHemisphere()),
            geometry.moveDEC);

    /*
  * Current RA wheel has a rotation limit of around 7 hours in each direction from home position.
  * Since tracking does not trigger the meridian flip, we try to extend the possible tracking time 
  * without reaching the RA ring end by executing the meridian flip before slewing to the target.
  * For this flip the RA and DEC rings have to be flipped by 180° (which is 12 RA hours). Based
  * on the physical RA ring limits, this means that the flip can only be executed during +/-[5h to 7h]
  * sections around the home position of RA. The tracking time will still be limited to around 2h in
  * worst case if the target is located right before the 5h mark during slewing. 
  */
    OAT_LOG(&_logger, DEBUG_COORD_CALC, "[MOUNT]: CalcSteppersIn: Limits are : %f to %f", geometry.raLimitL, geometry.raLimitR);

    const oat::core::SlewResult result = oat::core::calculateStepperPositions(geometry);

    if (pSolutions != nullptr)
    {
        for (int i = 0; i < 6; i++)
        {
            pSolutions[i] = result.solutions[i];
        }
    }

    OAT_LOG(&_logger, DEBUG_COORD_CALC, "[MOUNT]: CalcSteppersIn: Solution 1: %f, %f", -geometry.moveRA, geometry.moveDEC);
    OAT_LOG(&_logger, DEBUG_COORD_CALC, "[MOUNT]: CalcSteppersIn: Solution 2: %f, %f", -(geometry.moveRA - 12.0f), -geometry.moveDEC);
    OAT_LOG(&_logger, DEBUG_COORD_CALC, "[MOUNT]: CalcSteppersIn: Solution 3: %f, %f", -(geometry.moveRA + 12.0f), -geometry.moveDEC);

    switch (result.selected)
    {
        case oat::core::SlewSolution::FlipUpper:
            OAT_LOG(
                &_logger,
                DEBUG_COORD_CALC,
                "[MOUNT]: CalcSteppersIn: Using Solution 2, since hometargetDeltaRA %f (RA:%f) is past max limit %f, inverting both axes",
                geometry.homeTargetDeltaRA,
                geometry.moveRA,
                geometry.raLimitR);
            break;
        case oat::core::SlewSolution::FlipLower:
            OAT_LOG(
                &_logger,
                DEBUG_COORD_CALC,
                "[MOUNT]: CalcSteppersIn: Using solution 3 since homeTargetDeltaRA %f (RA:%f) is past min limit: %f, inverting both axes",
                geometry.homeTargetDeltaRA,
                geometry.moveRA,
                geometry.raLimitL);
            break;
        case oat::core::SlewSolution::Direct:
            OAT_LOG(&_logger,
                    DEBUG_COORD_CALC,
                    "[MOUNT]: CalcSteppersIn: Using solution 1 since targetRA %f is in range. RA: %f, DEC: %f",
                    geometry.homeTargetDeltaRA,
                    geometry.moveRA,
                    geometry.moveDEC);
            break;
    }

    // zeroPosDEC is the accumulated offset from zero (home) in degrees that one or more Sync commands have applied.
    OAT_LOG(&_logger, DEBUG_COORD_CALC, "[MOUNT]: CalcSteppersIn: Adjusted Target. RA: %f, DEC: %f", result.adjustedRA, result.adjustedDEC);
    OAT_LOG(&_logger,
            DEBUG_COORD_CALC,
            "[MOUNT]: CalcSteppersIn: adjusted DEC by _zeroPosDec: %f => DEC: %f",
            _zeroPosDec,
            result.adjustedDEC - _zeroPosDec);

    targetRASteps  = result.targetRASteps;
    targetDECSteps = result.targetDECSteps;
    OAT_LOG(&_logger, DEBUG_COORD_CALC, "[MOUNT]: CalcSteppersPost: ResultTarget Steps RA: %ld, DEC: %ld", targetRASteps, targetDECSteps);
}

oat::types::DayTime MountReadout::hourAngle()
{
    return HA();
}

float MountReadout::plannedRaSteps() const
{
    return _coordinator.slew().totalRaSteps();
}

float MountReadout::plannedDecSteps() const
{
    return _coordinator.slew().totalDecSteps();
}

oat::types::DayTime MountReadout::calculateHa()
{
    const oat::core::SiteConfig site = buildSiteConfig();
    oat::types::DayTime lst          = calculateLst();
    OAT_LOG(&_logger, DEBUG_INFO, "[MOUNT]: Calculating HA from LST: %s", oat::adapters::formatDayTime(lst));
    oat::types::DayTime ha = oat::core::SiderealClock::hourAngle(lst.getTotalHours(), site.polarisRaHour, site.polarisRaMinute, site.polarisRaSecond);
    OAT_LOG(&_logger, DEBUG_INFO, "[MOUNT]: HA is: %s", oat::adapters::formatDayTime(ha));
    return ha;
}

float MountReadout::getTrackedHours() const
{
    return _coordinator.tracking().trackedHours();
}

}  // namespace app
}  // namespace oat
