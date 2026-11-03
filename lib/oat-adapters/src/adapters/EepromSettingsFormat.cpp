#include "adapters/EepromSettingsFormat.hpp"

#include "Constants.hpp"
#include "ports/ILogger.hpp"

namespace oat
{
namespace adapters
{

// The platform-independant EEPROM class
//
// The on-device layout (addresses, flags, magic markers) is defined in hal::eeprom.
// Byte access goes through the injected IPersistentStore, so this file contains no
// platform code and no Arduino EEPROM calls: which medium backs the store (EEPROM
// cells on AVR, flash-emulated EEPROM on ESP32/RP2040, or RAM for USE_DUMMY_EEPROM)
// is decided once, in the composition root.
using namespace oat::hal::eeprom;

EepromSettingsFormat::EepromSettingsFormat(oat::ports::IPersistentStore &persistent, oat::ports::ILogger &logger, const AxisDefaults &defaults)
    : _defaults(defaults), _persistent(persistent), _log(logger)
{
    // A build with logging compiled out never touches the sink, which is also why a host test can
    // pass a throwaway one.
    (void) _log;
}

void EepromSettingsFormat::initialize()
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Startup with %d bytes", STORE_SIZE);

    displayContents();
}

// Update the given location with the given value
void EepromSettingsFormat::update(uint8_t location, uint8_t value)
{
    _persistent.writeByte(location, value);
}

// Complete the transaction
void EepromSettingsFormat::commit()
{
    _persistent.commit();
}

// Read the value at the given location
uint8_t EepromSettingsFormat::read(uint8_t location)
{
    return _persistent.readByte(location);
}

void EepromSettingsFormat::displayContents()
{
#if (DEBUG_LEVEL & (DEBUG_INFO | DEBUG_EEPROM))
    // Read the magic marker uint8_t and state
    uint16_t marker = readUint16(MAGIC_MARKER_AND_FLAGS_ADDR);
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Magic Marker: 0x%04X", marker);

    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Values? %s", ((marker & MAGIC_MARKER_MASK) == MAGIC_MARKER_VALUE) ? "Yes" : "No");
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Extended values? %s", ((marker & EXTENDED_FLAG) == EXTENDED_FLAG) ? "Yes" : "No");
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: IsPresent(EXTENDED)? %s", (EepromSettingsFormat::isPresent(EXTENDED_FLAG) ? "Yes" : "No"));
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored HATime: %.4f hours", getHATime().getTotalHours());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored UTC Offset: %d", getUtcOffset());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored Brightness: %d", getBrightness());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored RA Steps per Degree: %f", getRAStepsPerDegree());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored DEC Steps per Degree: %f", getDECStepsPerDegree());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored Speed Factor: %f", getSpeedFactor());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored Backlash Correction Steps: %d", getBacklashCorrectionSteps());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored Latitude: %.4f hours", getLatitude().getTotalHours());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored Longitude: %.4f hours", getLongitude().getTotalHours());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored Pitch Calibration Angle: %f", getPitchCalibrationAngle());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored Roll Calibration Angle: %f", getRollCalibrationAngle());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored RA Homing Offset: %ld", getRAHomingOffset());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored AZ Position: %ld", getAZPosition());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored ALT Position: %ld", getALTPosition());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored AZ Steps per Degree: %f", getAZStepsPerDegree());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored ALT Steps per Degree: %f", getALTStepsPerDegree());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored DEC Homing Offset : %ld", getDECHomingOffset());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored DEC Lower Limit: %ld", getDECLowerLimit());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored DEC Upper Limit: %ld", getDECUpperLimit());
    OAT_LOG(&_log, DEBUG_INFO, "[EEPROM]: Stored Last Flashed Version: %d", getLastFlashedVersion());
#endif
}

///////////////////////////////////////
// HELPER FUNCTIONS

// Helper to update the given location with the given 8-bit value
void EepromSettingsFormat::updateUint8(EepromSettingsFormat::ItemAddress location, uint8_t value)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Writing8 0x%04X (%d) to %d", value, value, location);
    update(location, value);
}

// Helper to read an 8-bit value from the given location
uint8_t EepromSettingsFormat::readUint8(EepromSettingsFormat::ItemAddress location)
{
    uint8_t value;
    value = read(location);
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Read8 0x%04X (%d) from %d", value, value, location);
    return value;
}

// Helper to update the given location with the given 8-bit value
void EepromSettingsFormat::updateInt8(EepromSettingsFormat::ItemAddress location, int8_t value)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Writing8 0x%04X (%d) to %d", value, value, location);
    update(location, static_cast<uint8_t>(value));
}

// Helper to read an 8-bit value from the given location
int8_t EepromSettingsFormat::readInt8(EepromSettingsFormat::ItemAddress location)
{
    int8_t value;
    value = static_cast<int8_t>(read(location));
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Read8 0x%04X (%d) from %d", value, value, location);
    return value;
}

// Helper to update the given location with the given 16-bit value
void EepromSettingsFormat::updateInt16(EepromSettingsFormat::ItemAddress location, int16_t value)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Writing16 0x%04X (%d) to %d", value, value, location);
    update(location, value & 0x00FF);
    update(location + 1, (value >> 8) & 0x00FF);
}

// Helper to read a 16-bit value from the given location
int16_t EepromSettingsFormat::readInt16(EepromSettingsFormat::ItemAddress location)
{
    uint8_t valLo   = read(location);
    uint8_t valHi   = read(location + 1);
    uint16_t uValue = (uint16_t) valLo + (uint16_t) valHi * 256;
    int16_t value   = static_cast<int16_t>(uValue);
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Read16 0x%04X (%d) from %d", value, value, location);
    return value;
}

// Helper to update the given location with the given 16-bit value
void EepromSettingsFormat::updateUint16(EepromSettingsFormat::ItemAddress location, uint16_t value)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Writing16 0x%04X (%d) to %d", value, value, location);
    update(location, value & 0x00FF);
    update(location + 1, (value >> 8) & 0x00FF);
}

// Helper to read a 16-bit value from the given location
uint16_t EepromSettingsFormat::readUint16(EepromSettingsFormat::ItemAddress location)
{
    uint8_t valLo  = read(location);
    uint8_t valHi  = read(location + 1);
    uint16_t value = (uint16_t) valLo + (uint16_t) valHi * 256;
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Read16 0x%04X (%d) from %d", value, value, location);
    return value;
}

// Helper to update the given location with the given 32-bit value
void EepromSettingsFormat::updateInt32(EepromSettingsFormat::ItemAddress location, int32_t value)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Writing32 0x%08lX (%ld) to %d", static_cast<unsigned long>(value), value, location);
    update(location, value & 0x00FF);
    update(location + 1, (value >> 8) & 0x00FF);
    update(location + 2, (value >> 16) & 0x00FF);
    update(location + 3, (value >> 24) & 0x00FF);
}

// Helper to read a 32-bit value from the given location
int32_t EepromSettingsFormat::readInt32(EepromSettingsFormat::ItemAddress location)
{
    uint8_t val1    = read(location);
    uint8_t val2    = read(location + 1);
    uint8_t val3    = read(location + 2);
    uint8_t val4    = read(location + 3);
    uint32_t uValue = (uint32_t) val1 + (uint32_t) val2 * 256 + (uint32_t) val3 * 256 * 256 + (uint32_t) val4 * 256 * 256 * 256;
    int32_t value   = static_cast<int32_t>(uValue);
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Read32 0x%08lX (%ld) from %d", static_cast<unsigned long>(value), value, location);
    return value;
}

// Check if the specified item is present in the core set.
// Returns: true - if marker is present and item flag is set
//          false - otherwise
bool EepromSettingsFormat::isPresent(ItemFlag item)
{
    uint16_t marker = readUint16(MAGIC_MARKER_AND_FLAGS_ADDR);

    unsigned check  = (MAGIC_MARKER_MASK | item);
    unsigned result = (MAGIC_MARKER_VALUE | item);
    bool res        = ((marker & check) == result);
    OAT_LOG(&_log,
            DEBUG_EEPROM,
            "[EEPROM]: IsDataPresent (0x%04X). Checking (0x%04X & 0x%04X) == 0x%04X => %d",
            item,
            marker,
            check,
            result,
            res);

    // Data is only present if both magic marker and item flag are present
    return res;
}

// Check if the specified item is present in the extended set.
// Returns: true - if marker is present, estended values are present, and the extended item flag is set
//          false - otherwise
bool EepromSettingsFormat::isPresentExtended(ExtendedItemFlag item)
{
    // Check if any extended data is present
    if (!isPresent(EXTENDED_FLAG))
        return false;  // No extended data present

    // Have extended data, now see if required item is available
    uint16_t marker = readUint16(EXTENDED_FLAGS_ADDR);

    bool result = (marker & item);
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: IsExtendedDataPresent (0x%04X). Checking (0x%04X & 0x%04X) => %d", item, marker, item, result);

    return result;
}

// Updates the core flags for the specified item to indicate it is present.
// Note it is only possible to add items, not to remove them.
void EepromSettingsFormat::updateFlags(ItemFlag item)
{
    uint16_t newMarkerAndFlags(MAGIC_MARKER_VALUE | item);

    // Grab any existing flags, if they're there
    uint16_t existingMarkerAndFlags = readUint16(MAGIC_MARKER_AND_FLAGS_ADDR);
    if ((existingMarkerAndFlags & MAGIC_MARKER_MASK) == MAGIC_MARKER_VALUE)
        newMarkerAndFlags |= (existingMarkerAndFlags & FLAGS_MASK);  // Accumulate flags

    updateUint16(MAGIC_MARKER_AND_FLAGS_ADDR, newMarkerAndFlags);
    // We will not commit until the actual item value has been written

    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Marker & flags updated from 0x%04X to 0x%04X", existingMarkerAndFlags, newMarkerAndFlags);
}

// Updates the core & extended flags for the specified extended item to indicate it is present.
// Note it is only possible to add items, not to remove them.
void EepromSettingsFormat::updateFlagsExtended(ExtendedItemFlag item)
{
    uint16_t extendedFlags(0);
    // Grab any existing flags, if they're there
    if (isPresent(EXTENDED_FLAG))
        extendedFlags = readUint16(EXTENDED_FLAGS_ADDR);

    updateFlags(EXTENDED_FLAG);
    updateUint16(EXTENDED_FLAGS_ADDR, extendedFlags | item);
    // We will not commit until the actual item value has been written

    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Extended flags updated from 0x%04X to 0x%04X", extendedFlags, extendedFlags | item);
}

///////////////////////////////////////
// APPLICATION INTERFACE

// Erase all data in the store.
void EepromSettingsFormat::clearConfiguration()
{
    for (int i = 0; i < STORE_SIZE; i++)
    {
        update(i, 0);
    }
    commit();  // Complete the transaction
}

// Return the saved Hour Angle (HA)
oat::types::DayTime EepromSettingsFormat::getHATime()
{
    // There is no item flag for HA - it is assumed to always be present

    return oat::types::DayTime(readUint8(HA_HOUR_ADDR), readUint8(HA_MINUTE_ADDR), 0);
}

// Store the Hour Angle (HA)
void EepromSettingsFormat::storeHATime(const oat::types::DayTime &ha)
{
    // There is no item flag for HA - it is assumed to always be present

    updateUint8(HA_HOUR_ADDR, ha.getHours());
    updateUint8(HA_MINUTE_ADDR, ha.getMinutes());
    commit();  // Complete the transaction
}

int EepromSettingsFormat::getUtcOffset()
{
    int utcOffset = 0;
    if (isPresentExtended(UTC_OFFSET_MARKER_FLAG))
    {
        utcOffset = readInt8(UTC_OFFSET_ADDR);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: UTC OFfset Marker OK! UTC Offset is %d", utcOffset);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for UTC Offset");
    }

    return utcOffset;
}

void EepromSettingsFormat::storeUtcOffset(int utcOffset)
{
    updateInt8(UTC_OFFSET_ADDR, utcOffset);
    updateFlagsExtended(UTC_OFFSET_MARKER_FLAG);
    commit();  // Complete the transaction
}

// Return the dimensionless brightness value for the display.
uint8_t EepromSettingsFormat::getBrightness()
{
    // There is no item flag for brightness - it is assumed to always be present

    uint8_t brightness = readUint8(LCD_BRIGHTNESS_ADDR);
    if (brightness == 0)
        brightness = 10;  // Have a reasonable minimum in case nothing is stored
    return brightness;    // dimensionless scalar
}

// Store the dimensionless brightness value for the display.
void EepromSettingsFormat::storeBrightness(uint8_t brightness)
{
    // There is no item flag for brightness - it is assumed to always be present
    updateUint8(LCD_BRIGHTNESS_ADDR, brightness);
    commit();  // Complete the transaction
}

// Return the RA steps per degree (actually microsteps per degree).
// If it is not present then the default uncalibrated _defaults.raStepsPerDegree value is returned.
float EepromSettingsFormat::getRAStepsPerDegree()
{
    float raStepsPerDegree(_defaults.raStepsPerDegree);  // Default value

    if (isPresentExtended(RA_NORM_STEPS_MARKER_FLAG))
    {
        // Latest version stores 100x steps/deg for 256 MS
        const float factor = SteppingStorageNormalized / _defaults.raSlewMicrosteps;
        raStepsPerDegree   = readInt32(RA_NORM_STEPS_DEGREE_ADDR) / factor;
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: RA Normed Marker Present! RA steps/deg is %f", raStepsPerDegree);
    }
    else if (isPresent(RA_STEPS_FLAG))
    {
        // Previous versions stored 10x steps/deg for the specific MS setting
        raStepsPerDegree = 0.1 * readInt16(RA_STEPS_DEGREE_ADDR);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: RA Marker OK! RA steps/deg is %f", raStepsPerDegree);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for RA steps");
    }

    return raStepsPerDegree;  // microsteps per degree
}

// Store the RA steps per degree (actually microsteps per degree).
void EepromSettingsFormat::storeRAStepsPerDegree(float raStepsPerDegree)
{
    // Store steps as 100x steps/deg at 256 MS.
    const float factor = SteppingStorageNormalized / _defaults.raSlewMicrosteps;
    int32_t val        = raStepsPerDegree * factor;
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Storing RA steps to %ld (%f)", val, raStepsPerDegree);

    updateInt32(RA_NORM_STEPS_DEGREE_ADDR, val);
    updateFlagsExtended(RA_NORM_STEPS_MARKER_FLAG);
    commit();  // Complete the transaction
}

// Return the DEC steps per degree for guiding (actually microsteps per degree).
// If it is not present then the default uncalibrated _defaults.decStepsPerDegree value is returned.
float EepromSettingsFormat::getDECStepsPerDegree()
{
    float decStepsPerDegree(_defaults.decStepsPerDegree);  // Default value

    if (isPresentExtended(DEC_NORM_STEPS_MARKER_FLAG))
    {
        // This version stored 100x steps/deg for 256 MS
        const float factor = SteppingStorageNormalized / _defaults.decSlewMicrosteps;
        decStepsPerDegree  = readInt32(DEC_NORM_STEPS_DEGREE_ADDR) / factor;
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: DEC Normed Marker Present! DEC steps/deg is %f", decStepsPerDegree);
    }
    else if (isPresent(DEC_STEPS_FLAG))
    {
        // Previous versions stored 10x steps/deg for the specific MS setting
        decStepsPerDegree = 0.1 * readInt16(DEC_STEPS_DEGREE_ADDR);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: DEC Marker OK! DEC steps/deg is %f", decStepsPerDegree);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for DEC steps");
    }

    return decStepsPerDegree;  // microsteps per degree
}

// Store the DEC steps per degree for guiding (actually microsteps per degree).
void EepromSettingsFormat::storeDECStepsPerDegree(float decStepsPerDegree)
{
    const float factor = SteppingStorageNormalized / _defaults.decSlewMicrosteps;
    int32_t val        = decStepsPerDegree * factor;
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Storing DEC steps to %ld (%f)", val, decStepsPerDegree);

    updateInt32(DEC_NORM_STEPS_DEGREE_ADDR, val);
    updateFlagsExtended(DEC_NORM_STEPS_MARKER_FLAG);
    commit();  // Complete the transaction
}

// Return the AZ steps per degree (actually microsteps per degree).
// If it is not present then the default uncalibrated AZ_STEPS_PER_DEGREE value is returned.
float EepromSettingsFormat::getAZStepsPerDegree()
{
#if AZ_STEPPER_TYPE != STEPPER_TYPE_NONE
    float azStepsPerDegree(_defaults.azStepsPerDegree);  // Default value
#else
    float azStepsPerDegree(1);  // Default value
#endif

    if (isPresentExtended(AZ_NORM_STEPS_MARKER_FLAG))
    {
#if (AZ_STEPPER_TYPE != STEPPER_TYPE_NONE)
        // Latest version stores 100x steps/deg for 256 MS
        const float factor = SteppingStorageNormalized / _defaults.azMicrosteps;
        azStepsPerDegree   = readInt32(AZ_NORM_STEPS_DEGREE_ADDR) / factor;
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: AZ Normed Marker Present! AZ steps/deg is %f", azStepsPerDegree);
#else
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: AZ marker present but AZ axis disabled; ignoring stored value");
#endif
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for AZ steps");
    }

    return azStepsPerDegree;  // microsteps per degree
}

// Store the AZ steps per degree (actually microsteps per degree).
void EepromSettingsFormat::storeAZStepsPerDegree(float azStepsPerDegree)
{
    // Store steps as 100x steps/deg at 256 MS.
#if (AZ_STEPPER_TYPE != STEPPER_TYPE_NONE)
    const float factor = SteppingStorageNormalized / _defaults.azMicrosteps;
    int32_t val        = azStepsPerDegree * factor;
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Storing AZ steps to %ld (%f)", val, azStepsPerDegree);

    updateInt32(AZ_NORM_STEPS_DEGREE_ADDR, val);
    updateFlagsExtended(AZ_NORM_STEPS_MARKER_FLAG);
    commit();  // Complete the transaction
#else
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Skipping AZ steps store; AZ axis disabled");
    (void) azStepsPerDegree;
#endif
}

// Return the ALT steps per degree (actually microsteps per degree).
// If it is not present then the default uncalibrated ALT_STEPS_PER_DEGREE value is returned.
float EepromSettingsFormat::getALTStepsPerDegree()
{
#if (ALT_STEPPER_TYPE != STEPPER_TYPE_NONE)
    float azStepsPerDegree(_defaults.altStepsPerDegree);  // Default value
#else
    float azStepsPerDegree(1);  // Default value
#endif

    if (isPresentExtended(ALT_NORM_STEPS_MARKER_FLAG))
    {
#if (ALT_STEPPER_TYPE != STEPPER_TYPE_NONE)
        // Latest version stores 100x steps/deg for 256 MS
        const float factor = SteppingStorageNormalized / _defaults.altMicrosteps;
        azStepsPerDegree   = readInt32(ALT_NORM_STEPS_DEGREE_ADDR) / factor;
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: ALT Normed Marker Present! ALT steps/deg is %f", azStepsPerDegree);
#else
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: ALT marker present but ALT axis disabled; ignoring stored value");
#endif
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for ALT steps");
    }

    return azStepsPerDegree;  // microsteps per degree
}

// Store the ALT steps per degree (actually microsteps per degree).
void EepromSettingsFormat::storeALTStepsPerDegree(float azStepsPerDegree)
{
    // Store steps as 100x steps/deg at 256 MS.
#if (ALT_STEPPER_TYPE != STEPPER_TYPE_NONE)
    const float factor = SteppingStorageNormalized / _defaults.altMicrosteps;
    int32_t val        = azStepsPerDegree * factor;
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Storing ALT steps to %ld (%f)", val, azStepsPerDegree);

    updateInt32(ALT_NORM_STEPS_DEGREE_ADDR, val);
    updateFlagsExtended(ALT_NORM_STEPS_MARKER_FLAG);
    commit();  // Complete the transaction
#else
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Skipping ALT steps store; ALT axis disabled");
    (void) azStepsPerDegree;
#endif
}

int16_t EepromSettingsFormat::getLastFlashedVersion()
{
    if (isPresentExtended(LAST_FLASHED_MARKER_FLAG))
    {
        // This version stored 100x steps/deg for 256 MS
        int16_t version = readInt16(LAST_FLASHED_VERSION);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Last Flashed version Marker Present! last version %d", version);
        return version;
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for Last Flashed Version");
    }
    return 0;
}

void EepromSettingsFormat::storeLastFlashedVersion(int16_t version)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Storing Last flashed version (%d)", version);
    updateInt16(LAST_FLASHED_VERSION, version);
    updateFlagsExtended(LAST_FLASHED_MARKER_FLAG);
    commit();  // Complete the transaction
}

// Return the Speed Factor scalar (dimensionless).
// If it is not present then the default uncalibrated value of 1.0 is returned.
float EepromSettingsFormat::getSpeedFactor()
{
    float speedFactor(1.0);  // Default uncalibrated value

    if (isPresent(SPEED_FACTOR_FLAG))
    {
        // Speed factor bytes are in split locations :-(
        int val     = readUint8(SPEED_FACTOR_LOW_ADDR) + (int) readUint8(SPEED_FACTOR_HIGH_ADDR) * 256;
        speedFactor = 1.0 + val / 10000.0;
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Speed Marker OK! Speed adjust is %d, speedFactor is %f", val, speedFactor);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for speed factor");
    }

    return speedFactor;
}

// Store the Speed Factor (dimensionless).
void EepromSettingsFormat::storeSpeedFactor(float speedFactor)
{
    // Store the fractional speed factor since it is a number very close to 1
    int32_t val = (speedFactor - 1.0f) * 10000.0f;
    val         = oat::types::clamp(val, (int32_t) INT16_MIN, (int32_t) INT16_MAX);
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Storing Speed Factor to %ld (%f)", val, speedFactor);

    // Speed factor bytes are in split locations :-(
    updateUint8(SPEED_FACTOR_LOW_ADDR, val & 0xFF);
    updateUint8(SPEED_FACTOR_HIGH_ADDR, (val >> 8) & 0xFF);
    updateFlags(SPEED_FACTOR_FLAG);
    commit();  // Complete the transaction
}

// Return the Backlash Correction step count (microsteps).
// If it is not present then the default value from the configuration is returned.
int16_t EepromSettingsFormat::getBacklashCorrectionSteps()
{
    // Use nominal default values
    int16_t backlashCorrectionSteps(_defaults.backlashSteps);

    if (isPresent(BACKLASH_STEPS_FLAG))
    {
        backlashCorrectionSteps = readInt16(BACKLASH_STEPS_ADDR);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Backlash Steps Marker OK! Backlash correction is %d", backlashCorrectionSteps);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for backlash correction");
    }

    return backlashCorrectionSteps;  // Microsteps (slew)
}

// Store the Backlash Correction step count (microsteps).
void EepromSettingsFormat::storeBacklashCorrectionSteps(int16_t backlashCorrectionSteps)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Write: Updating Backlash to %d", backlashCorrectionSteps);

    updateInt16(BACKLASH_STEPS_ADDR, backlashCorrectionSteps);
    updateFlags(BACKLASH_STEPS_FLAG);
    commit();  // Complete the transaction
}

// Return the stored location types::Latitude.
// If it is not present then the default value of 45 degrees North is returned.
oat::types::Latitude EepromSettingsFormat::getLatitude()
{
    oat::types::Latitude latitude(45.0);  // Default value (degrees, +ve is North)

    if (isPresent(LATITUDE_FLAG))
    {
        latitude = oat::types::Latitude(1.0f * readInt16(LATITUDE_ADDR) / 100.0f);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Latitude marker OK! Latitude is %.4f hours", latitude.getTotalHours());
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for latitude");
    }

    return latitude;  // Object
}

// Store the configured location types::Latitude.
void EepromSettingsFormat::storeLatitude(const oat::types::Latitude &latitude)
{
    int32_t val = static_cast<int32_t>(roundf(latitude.getTotalHours() * 100.0f));
    val         = oat::types::clamp(val, (int32_t) INT16_MIN, (int32_t) INT16_MAX);
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Storing latitude as %ld (%f)", val, latitude.getTotalHours());

    updateInt16(LATITUDE_ADDR, val);
    updateFlags(LATITUDE_FLAG);
    commit();  // Complete the transaction
}

// Return the stored location types::Longitude.
// If it is not present then the default value of 100 degrees East is returned.
oat::types::Longitude EepromSettingsFormat::getLongitude()
{
    oat::types::Longitude longitude(100.0);  // Default value (degrees, +ve is East)

    if (isPresent(LONGITUDE_FLAG))
    {
        longitude = oat::types::Longitude(1.0f * readInt16(LONGITUDE_ADDR) / 100.0f);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Longitude marker OK! Longitude is %.4f hours", longitude.getTotalHours());
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for longitude");
    }

    return longitude;  // Object
}

// Store the configured location types::Longitude.
void EepromSettingsFormat::storeLongitude(const oat::types::Longitude &longitude)
{
    int32_t val = static_cast<int32_t>(roundf(longitude.getTotalHours() * 100.0f));
    val         = oat::types::clamp(val, (int32_t) INT16_MIN, (int32_t) INT16_MAX);
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Storing longitude as %ld (%f)", val, longitude.getTotalHours());

    updateInt16(LONGITUDE_ADDR, val);
    updateFlags(LONGITUDE_FLAG);
    commit();  // Complete the transaction
}

// Return the stored Pitch Calibration Angle (degrees).
// If it is not present then the default value of 0 degrees.
float EepromSettingsFormat::getPitchCalibrationAngle()
{
    float pitchCalibrationAngle(0);  // degrees

    if (isPresent(PITCH_OFFSET_FLAG))
    {
        int32_t val           = readUint16(PITCH_OFFSET_ADDR);
        pitchCalibrationAngle = (val - 16384) / 100.0;
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Pitch Offset Marker OK! Pitch Offset is %ld (%f)", val, pitchCalibrationAngle);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for Pitch Offset");
    }

    return pitchCalibrationAngle;  // degrees
}

// Store the configured Pitch Calibration Angle (degrees).
void EepromSettingsFormat::storePitchCalibrationAngle(float pitchCalibrationAngle)
{
    int32_t val = (pitchCalibrationAngle * 100) + 16384;
    val         = oat::types::clamp(val, (int32_t) INT16_MIN, (int32_t) INT16_MAX);
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Storing Pitch calibration %ld (%f)", val, pitchCalibrationAngle);

    updateInt16(PITCH_OFFSET_ADDR, val);
    updateFlags(PITCH_OFFSET_FLAG);
    commit();  // Complete the transaction
}

// Return the stored Roll Calibration Angle (degrees).
// If it is not present then the default value of 0 degrees.
float EepromSettingsFormat::getRollCalibrationAngle()
{
    float rollCalibrationAngle(0);  // degrees

    if (isPresent(ROLL_OFFSET_FLAG))
    {
        int32_t val          = readUint16(ROLL_OFFSET_ADDR);
        rollCalibrationAngle = (val - 16384) / 100.0;
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Roll Offset Marker OK! Roll Offset is %ld (%f)", val, rollCalibrationAngle);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored value for Roll Offset");
    }

    return rollCalibrationAngle;  // degrees
}

// Store the configured Roll Calibration Angle (degrees).
void EepromSettingsFormat::storeRollCalibrationAngle(float rollCalibrationAngle)
{
    int32_t val = (rollCalibrationAngle * 100) + 16384;
    val         = oat::types::clamp(val, (int32_t) INT16_MIN, (int32_t) INT16_MAX);
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Storing Roll calibration %ld (%f)", val, rollCalibrationAngle);

    updateInt16(ROLL_OFFSET_ADDR, val);
    updateFlags(ROLL_OFFSET_FLAG);
    commit();  // Complete the transaction
}

// Return the stored DEC Lower Limit (slew microsteps relative to home).
// If it is not present then the default value of 0 steps (limits are disabled).
float EepromSettingsFormat::getDECLowerLimit()
{
    float decLowerLimit(0);  // limit angle (deg)

    // Note that flags doesn't verify that _both_ DEC limits have been written - these should always be stored as a pair
    if (isPresentExtended(DEC_LIMIT_MARKER_FLAG))
    {
        decLowerLimit = readInt32(DEC_LOWER_LIMIT_ADDR) / 100.0f;
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: DEC lower limit read as %f", decLowerLimit);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored values for DEC limits");
    }

    return decLowerLimit;  // limit angle (deg)
}

// Store the configured DEC Lower Limit Pos (slew microsteps relative to home).
void EepromSettingsFormat::storeDECLowerLimit(float decLowerLimit)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Write: Updating DEC Lower Limit to %ld", decLowerLimit);

    // Note that flags doesn't verify that _both_ DEC limits have been written - these should always be stored as a pair
    updateInt32(DEC_LOWER_LIMIT_ADDR, static_cast<int32_t>(roundf(decLowerLimit * 100.0f)));
    updateFlagsExtended(DEC_LIMIT_MARKER_FLAG);
    commit();  // Complete the transaction
}

// Return the stored DEC Upper Limit (slew microsteps relative to home).
// If it is not present then the default value of 0 steps (limits are disabled).
float EepromSettingsFormat::getDECUpperLimit()
{
    float decUpperLimit(0);  // limit angle (deg)

    // Note that flags doesn't verify that _both_ DEC limits have been written - these should always be stored as a pair
    if (isPresentExtended(DEC_LIMIT_MARKER_FLAG))
    {
        decUpperLimit = readInt32(DEC_UPPER_LIMIT_ADDR) / 100.0f;
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: DEC upper limit read as %f", decUpperLimit);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored values for DEC limits");
    }

    return decUpperLimit;  // limit angle (deg)
}

// Store the configured DEC Upper Limit Pos (slew microsteps relative to home).
void EepromSettingsFormat::storeDECUpperLimit(float decUpperLimit)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Write: Updating DEC Upper Limit to %ld", decUpperLimit);

    // Note that flags doesn't verify that _both_ DEC limits have been written - these should always be stored as a pair
    updateInt32(DEC_UPPER_LIMIT_ADDR, static_cast<int32_t>(roundf(decUpperLimit * 100.0f)));
    updateFlagsExtended(DEC_LIMIT_MARKER_FLAG);
    commit();  // Complete the transaction
}

// Get the configured RA Homing offset for Hall sensor homing (slew microsteps relative to home).
int32_t EepromSettingsFormat::getRAHomingOffset()
{
    int32_t raHomingOffset(0);  // microsteps (slew)

    if (isPresentExtended(RA_HOMING_MARKER_FLAG))
    {
        raHomingOffset = readInt32(RA_HOMING_OFFSET_ADDR);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: RA Homing offset read as %ld", raHomingOffset);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored values for RA Homing offset");
    }

    return raHomingOffset;  // microsteps (slew)
}

// Get the configured DEC Homing offset for Hall sensor homing (slew microsteps relative to home).
int32_t EepromSettingsFormat::getDECHomingOffset()
{
    int32_t decHomingOffset(0);  // microsteps (slew)

    if (isPresentExtended(DEC_HOMING_MARKER_FLAG))
    {
        decHomingOffset = readInt32(DEC_HOMING_OFFSET_ADDR);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: DEC Homing offset read as %ld", decHomingOffset);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored values for DEC Homing offset");
    }

    return decHomingOffset;  // microsteps (slew)
}

// Store the configured RA Homing offset for Hall sensor homing (slew microsteps relative to home).
void EepromSettingsFormat::storeRAHomingOffset(int32_t raHomingOffset)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Write: Updating RA Homing offset to %ld", raHomingOffset);

    updateInt32(RA_HOMING_OFFSET_ADDR, raHomingOffset);
    updateFlagsExtended(RA_HOMING_MARKER_FLAG);
    commit();  // Complete the transaction
}

// Store the configured DEC Homing offset for Hall sensor homing (slew microsteps relative to home).
void EepromSettingsFormat::storeDECHomingOffset(int32_t decHomingOffset)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Write: Updating DEC Homing offset to %ld", decHomingOffset);

    updateInt32(DEC_HOMING_OFFSET_ADDR, decHomingOffset);
    updateFlagsExtended(DEC_HOMING_MARKER_FLAG);
    commit();  // Complete the transaction
}

// Get the current AZ position from home (in steps)
int32_t EepromSettingsFormat::getAZPosition()
{
    int32_t azPosition(0);  // microsteps (slew)

    if (isPresentExtended(AZ_POSITION_MARKER_FLAG))
    {
        azPosition = readInt32(AZ_POSITION_ADDR);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: AZ position read as %ld", azPosition);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored values for AZ position");
    }

    return azPosition;  // microsteps (slew)
}

// Store the current AZ position (in steps)
void EepromSettingsFormat::storeAZPosition(int32_t azPosition)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Write: Updating AZ Position to %ld", azPosition);

    updateInt32(AZ_POSITION_ADDR, azPosition);
    updateFlagsExtended(AZ_POSITION_MARKER_FLAG);
    commit();  // Complete the transaction
}

// Get the current ALT position from home (in steps)
int32_t EepromSettingsFormat::getALTPosition()
{
    int32_t altPosition(0);  // microsteps (slew)

    if (isPresentExtended(ALT_POSITION_MARKER_FLAG))
    {
        altPosition = readInt32(ALT_POSITION_ADDR);
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: ALT position read as %ld", altPosition);
    }
    else
    {
        OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: No stored values for ALT position");
    }

    return altPosition;  // microsteps (slew)
}

// Store the current ALT position in steps
void EepromSettingsFormat::storeALTPosition(int32_t altPosition)
{
    OAT_LOG(&_log, DEBUG_EEPROM, "[EEPROM]: Write: Updating ALT Position to %ld", altPosition);

    updateInt32(ALT_POSITION_ADDR, altPosition);
    updateFlagsExtended(ALT_POSITION_MARKER_FLAG);
    commit();  // Complete the transaction
}

}  // namespace adapters
}  // namespace oat
