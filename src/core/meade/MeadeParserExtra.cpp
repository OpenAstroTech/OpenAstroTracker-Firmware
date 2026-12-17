/**
 * @file MeadeParserExtra.cpp
 * @brief Extra-family (`:X...`) dispatcher for the Meade LX200 parser.
 *
 * Two-level dispatch: :X<family><leaf-payload> where family is one of
 * FR (factory reset), D (drift alignment), G (Get-leaves), S (Set-leaves),
 * or L (Level-leaves).
 */

#include "MeadeParser.hpp"
#include "MeadeParserHelpers.hpp"

#include <stdlib.h>
#include <string.h>

namespace oat
{
namespace core
{
namespace meade
{

namespace
{

// The slot digit 0-4 of :XSWS/K/D and :XGWN, or -1.
int parseWifiSlot(char digit)
{
    if (digit < '0' || digit > '9' || !wifi::isValidSlot(digit - '0'))
    {
        return -1;
    }
    return digit - '0';
}

void handleExtraGetLeaf(MeadeResponse &r, const char *leafInput, IMeadeExtraHandlers &h)
{
    if (leafInput == nullptr || leafInput[0] == '\0')
    {
        return;
    }

    if (isExact(leafInput, "R"))
    {
        fillNumericFloatResponse(r, h.onGetRaStepsPerDegree(), 1);
        return;
    }
    if (isExact(leafInput, "D"))
    {
        fillNumericFloatResponse(r, h.onGetDecStepsPerDegree(), 1);
        return;
    }
    if (isExact(leafInput, "DL"))
    {
        ExtraDecLimits lim = h.onGetDecLimits();
        fillDecLimitsPairResponse(r, lim.lo, lim.hi);
        return;
    }
    if (isExact(leafInput, "DLL"))
    {
        fillNumericFloatResponse(r, h.onGetDecLimits().lo, 1);
        return;
    }
    if (isExact(leafInput, "DLU"))
    {
        fillNumericFloatResponse(r, h.onGetDecLimits().hi, 1);
        return;
    }
    if (startsWith(leafInput, "DL"))
    {
        fillBooleanResponse(r, false);
        return;
    }
    if (isExact(leafInput, "DP"))
    {
        fillBooleanResponse(r, false);
        return;
    }
    if (isExact(leafInput, "S"))
    {
        fillNumericFloatResponse(r, h.onGetTrackingSpeedCalibration(), 5);
        return;
    }
    if (isExact(leafInput, "ST"))
    {
        fillNumericFloatResponse(r, h.onGetRemainingSafeTime(), 7);
        return;
    }
    if (isExact(leafInput, "T"))
    {
        fillNumericFloatResponse(r, h.onGetTrackingSpeed(), 7);
        return;
    }
    if (isExact(leafInput, "B"))
    {
        fillIntResponse(r, h.onGetBacklashSteps());
        return;
    }
    if (isExact(leafInput, "A"))
    {
        fillNumericFloatResponse(r, h.onGetAltStepsPerDegree(), 1);
        return;
    }
    if (isExact(leafInput, "AH"))
    {
        fillFramedTextResponse(r, h.onGetAutoHomingStates());
        return;
    }
    if (isExact(leafInput, "AA"))
    {
        ExtraAzAltPositions p = h.onGetAzAltPositions();
        fillLongPairPipeResponse(r, p.az, p.alt);
        return;
    }
    if (isExact(leafInput, "Z"))
    {
        fillNumericFloatResponse(r, h.onGetAzStepsPerDegree(), 1);
        return;
    }
    if (startsWith(leafInput, "C"))
    {
        // Payload format: "<ra>*<dec>" — float pair separated by '*'.
        const char *payload = leafInput + 1;
        const char *star    = strchr(payload, '*');
        if (star == nullptr || star == payload)
        {
            return;
        }
        const float raCoord    = static_cast<float>(strtod(payload, nullptr));
        const float decCoord   = static_cast<float>(strtod(star + 1, nullptr));
        ExtraStepperCoords pos = h.onGetTargetCoordinatePositions(raCoord, decCoord);
        fillLongPairPipeResponse(r, pos.raPos, pos.decPos);
        return;
    }
    if (isExact(leafInput, "MS"))
    {
        fillFramedTextResponse(r, h.onGetStepperInfo());
        return;
    }
    if (startsWith(leafInput, "M"))
    {
        fillFramedTextResponse(r, h.onGetMountHardwareInfo());
        return;
    }
    if (isExact(leafInput, "O"))
    {
        fillLiteralResponse(r, h.onGetLogBuffer());
        return;
    }
    if (isExact(leafInput, "OTA"))
    {
        fillFramedTextResponse(r, h.onGetOtaState());
        return;
    }
    // H-family keys: order matters — exact matches ("HR", "HD", "HS", "H")
    // must precede startsWith("H") which acts as catch-all for unknown H- keys.
    if (isExact(leafInput, "HR"))
    {
        fillLongResponse(r, h.onGetRaHomingOffset());
        return;
    }
    if (isExact(leafInput, "HD"))
    {
        fillLongResponse(r, h.onGetDecHomingOffset());
        return;
    }
    if (isExact(leafInput, "HS"))
    {
        fillHemisphereResponse(r, h.onGetHemisphere());
        return;
    }
    if (isExact(leafInput, "H"))
    {
        ExtraHms t = h.onGetHourAngle();
        fillCompactHmsResponse(r, t.hours, t.minutes, t.seconds);
        return;
    }
    if (startsWith(leafInput, "H"))
    {
        fillBooleanResponse(r, false);
        return;
    }
    if (isExact(leafInput, "L"))
    {
        ExtraHms t = h.onGetLocalSiderealTime();
        fillCompactHmsResponse(r, t.hours, t.minutes, t.seconds);
        return;
    }
    if (isExact(leafInput, "N"))
    {
        fillFramedTextResponse(r, h.onGetNetworkStatus());
        return;
    }
    if (isExact(leafInput, "WS"))
    {
        fillFramedTextResponse(r, h.onGetWifiSettings());
        return;
    }
    if (isExact(leafInput, "WL"))
    {
        fillFramedTextResponse(r, h.onGetWifiScanState());
        return;
    }
    if (startsWith(leafInput, "WL"))
    {
        // One or two digits
        const char *digits = leafInput + 2;
        const char *entry  = nullptr;
        if (digits[0] >= '0' && digits[0] <= '9' && (digits[1] == '\0' || (digits[1] >= '0' && digits[1] <= '9' && digits[2] == '\0')))
        {
            const int index = (digits[1] == '\0') ? (digits[0] - '0') : ((digits[0] - '0') * 10 + (digits[1] - '0'));
            entry           = h.onGetWifiScanEntry(index);
        }
        if (entry == nullptr)
        {
            fillBooleanResponse(r, false);
            return;
        }
        fillFramedTextResponse(r, entry);
        return;
    }
    if (startsWith(leafInput, "WN"))
    {
        const int slot = parseWifiSlot(leafInput[2]);
        if (slot < 0 || leafInput[3] != '\0')
        {
            fillBooleanResponse(r, false);
            return;
        }
        fillFramedTextResponse(r, h.onGetWifiNetwork(slot));
        return;
    }
    return;
}

// :XSW<leaf># — Wi-Fi settings. Every value is checked here, so the handlers only stage or apply it.
bool handleWifiSetLeaf(const char *leafInput, IMeadeExtraHandlers &h)
{
    if (isExact(leafInput, "A"))
    {
        return h.onApplyWifiSettings();
    }
    if (isExact(leafInput, "C"))
    {
        return h.onClearWifiSettings();
    }
    if (isExact(leafInput, "X"))
    {
        return h.onDiscardWifiSettings();
    }
    if (isExact(leafInput, "L"))
    {
        return h.onStartWifiScan();
    }
    if (leafInput[0] == 'M')
    {
        const char digit = leafInput[1];
        if (digit < '0' || digit > '9' || leafInput[2] != '\0' || !wifi::isValidMode(digit - '0'))
        {
            return false;
        }
        return h.onStageWifiMode(digit - '0');
    }
    if (leafInput[0] == 'D')
    {
        const int slot = parseWifiSlot(leafInput[1]);
        if (slot < 0 || leafInput[2] != '\0')
        {
            return false;
        }
        return h.onDeleteWifiNetwork(slot);
    }

    wifi::WifiField field;
    const char *hex = leafInput + 1;
    int slot        = -1;
    switch (leafInput[0])
    {
        case 'S':
            field = wifi::WifiField::StationSsid;
            break;
        case 'K':
            field = wifi::WifiField::StationKey;
            break;
        case 'P':
            field = wifi::WifiField::AccessPointKey;
            break;
        case 'H':
            field = wifi::WifiField::Hostname;
            break;
        default:
            return false;
    }
    if (field == wifi::WifiField::StationSsid || field == wifi::WifiField::StationKey)
    {
        // <n>,<hex>
        slot = parseWifiSlot(leafInput[1]);
        if (slot < 0 || leafInput[2] != ',')
        {
            return false;
        }
        hex = leafInput + 3;
    }
    char value[wifi::MaxKeyLength + 1];
    if (!wifi::decodeHex(hex, value, wifi::maxLength(field) + 1) || !wifi::isValidValue(field, value))
    {
        return false;
    }
    const bool staged = (slot >= 0) ? h.onStageWifiNetwork(slot, field, value) : h.onStageWifiValue(field, value);
    memset(value, 0, sizeof(value));  // Do not leave a key on the stack
    return staged;
}

void handleExtraSetLeaf(MeadeResponse &r, const char *leafInput, IMeadeExtraHandlers &h)
{
    if (leafInput == nullptr || leafInput[0] == '\0')
    {
        return;
    }

    if (isExact(leafInput, "OTA"))
    {
        fillBooleanResponse(r, h.onConfirmOta());
        return;
    }
    if (startsWith(leafInput, "W"))
    {
        fillBooleanResponse(r, handleWifiSetLeaf(leafInput + 1, h));
        return;
    }

    if (isExact(leafInput, "DLl"))
    {
        h.onClearDecLimitLower();
        return;
    }
    if (isExact(leafInput, "DLu"))
    {
        h.onClearDecLimitUpper();
        return;
    }
    if (startsWith(leafInput, "DLL"))
    {
        const char *payload    = leafInput + 3;
        const bool havePayload = payload[0] != '\0';
        const float value      = havePayload ? static_cast<float>(strtod(payload, nullptr)) : 0.0f;
        h.onSetDecLimitLower(havePayload, value);
        return;
    }
    if (startsWith(leafInput, "DLU"))
    {
        const char *payload    = leafInput + 3;
        const bool havePayload = payload[0] != '\0';
        const float value      = havePayload ? static_cast<float>(strtod(payload, nullptr)) : 0.0f;
        h.onSetDecLimitUpper(havePayload, value);
        return;
    }
    if (startsWith(leafInput, "DP"))
    {
        return;
    }
    if (startsWith(leafInput, "HR"))
    {
        h.onSetRaHomingOffset(strtol(leafInput + 2, nullptr, 10));
        return;
    }
    if (startsWith(leafInput, "HD"))
    {
        h.onSetDecHomingOffset(strtol(leafInput + 2, nullptr, 10));
        return;
    }
    if (startsWith(leafInput, "D") && leafInput[1] != '\0')
    {
        const float v = static_cast<float>(strtod(leafInput + 1, nullptr));
        if (v > 0.0f)
        {
            h.onSetDecStepsPerDegree(v);
        }
        return;
    }
    if (startsWith(leafInput, "R"))
    {
        h.onSetRaStepsPerDegree(static_cast<float>(strtod(leafInput + 1, nullptr)));
        return;
    }
    if (startsWith(leafInput, "A"))
    {
        h.onSetAzStepsPerDegree(static_cast<float>(strtod(leafInput + 1, nullptr)));
        return;
    }
    if (startsWith(leafInput, "L"))
    {
        h.onSetAltStepsPerDegree(static_cast<float>(strtod(leafInput + 1, nullptr)));
        return;
    }
    if (startsWith(leafInput, "S"))
    {
        h.onSetTrackingSpeedCalibration(static_cast<float>(strtod(leafInput + 1, nullptr)));
        return;
    }
    if (startsWith(leafInput, "T"))
    {
        h.onSetTrackingStepperPosition(strtol(leafInput + 1, nullptr, 10));
        return;
    }
    if (startsWith(leafInput, "M"))
    {
        h.onSetManualSlewMode(leafInput[1] == '1');
        return;
    }
    if (startsWith(leafInput, "X"))
    {
        h.onSetRaManualSpeed(static_cast<float>(strtod(leafInput + 1, nullptr)));
        return;
    }
    if (startsWith(leafInput, "Y"))
    {
        h.onSetDecManualSpeed(static_cast<float>(strtod(leafInput + 1, nullptr)));
        return;
    }
    if (startsWith(leafInput, "B"))
    {
        h.onSetBacklashCorrection(static_cast<int>(strtol(leafInput + 1, nullptr, 10)));
        return;
    }
}

void handleExtraLevelLeaf(MeadeResponse &r, const char *leafInput, IMeadeExtraHandlers &h)
{
    if (!h.onLevelIsAvailable())
    {
        fillBooleanResponse(r, false);
        return;
    }

    if (leafInput == nullptr || leafInput[0] == '\0')
    {
        return;
    }

    if (startsWith(leafInput, "GR"))
    {
        ExtraPitchRoll pr = h.onLevelGetReferenceAngles();
        fillAnglePair4Response(r, pr.pitch, pr.roll);
        return;
    }
    if (startsWith(leafInput, "GC"))
    {
        ExtraPitchRoll pr = h.onLevelGetCurrentAngles();
        fillAnglePair4Response(r, pr.pitch, pr.roll);
        return;
    }
    if (startsWith(leafInput, "GT"))
    {
        fillNumericFloatResponse(r, h.onLevelGetTemperature(), 1);
        return;
    }
    if (startsWith(leafInput, "G"))
    {
        return;
    }
    if (startsWith(leafInput, "SP"))
    {
        h.onLevelSetReferencePitch(static_cast<float>(strtod(leafInput + 2, nullptr)));
        fillBooleanResponse(r, true);
        return;
    }
    if (startsWith(leafInput, "SR"))
    {
        h.onLevelSetReferenceRoll(static_cast<float>(strtod(leafInput + 2, nullptr)));
        fillBooleanResponse(r, true);
        return;
    }
    if (startsWith(leafInput, "S"))
    {
        return;
    }
    if (startsWith(leafInput, "1"))
    {
        h.onLevelStartup();
        fillBooleanResponse(r, true);
        return;
    }
    if (startsWith(leafInput, "0"))
    {
        h.onLevelShutdown();
        fillBooleanResponse(r, true);
        return;
    }

    // Echo "L" + the original leaf input, matching legacy behavior.
    char echoed[MeadeResponse::Capacity];
    echoed[0] = 'L';
    size_t i  = 0;
    for (; leafInput[i] != '\0' && (i + 2) < sizeof(echoed); ++i)
    {
        echoed[i + 1] = leafInput[i];
    }
    echoed[i + 1] = '\0';
    fillLevelUnknownResponse(r, echoed);
}

}  // namespace

void handleMeadeExtra(MeadeResponse &r, const char *suffix, IMeadeExtraHandlers &h)
{
    if (suffix == nullptr || suffix[0] == '\0')
    {
        return;
    }

    if (startsWith(suffix, "FR"))
    {
        h.onFactoryReset();
        fillBooleanResponse(r, true);
        return;
    }

    if (startsWith(suffix, "D"))
    {
        const int duration = static_cast<int>(strtol(suffix + 1, nullptr, 10)) - 3;
        h.onDriftAlignment(duration);
        return;
    }

    if (startsWith(suffix, "G"))
    {
        handleExtraGetLeaf(r, suffix + 1, h);
        return;
    }

    if (startsWith(suffix, "S"))
    {
        handleExtraSetLeaf(r, suffix + 1, h);
        return;
    }

    if (startsWith(suffix, "L"))
    {
        handleExtraLevelLeaf(r, suffix + 1, h);
        return;
    }
}

}  // namespace meade
}  // namespace core
}  // namespace oat
