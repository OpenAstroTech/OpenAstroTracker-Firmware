// Wire-byte tests for the Meade Extra dispatcher (`handleMeadeExtra`).
//
// Covers representative `:X...` sub-commands across the five family branches:
//   - FactoryReset    (`:XFR`)             → "1#"
//   - DriftAlignment  (`:XD<duration>`)    → "" (no-op on the dispatcher level)
//   - Get-leaves      (`:XG...`)           → diverse tag shapes
//   - Set-leaves      (`:XS...`)           → "" with side-effects on handler
//   - Level-leaves    (`:XL...`)           → SetSuccess / pair / fallback
//
// Compile-time hardware guards live in the overrides; the dispatcher itself
// is hardware-agnostic and exercised directly here via a fake handler.

#include <gtest/gtest.h>
#include <string>

#include "core/meade/MeadeParser.hpp"

namespace meade = oat::core::meade;

namespace
{

class FakeExtra : public meade::IMeadeExtraHandlers
{
  public:
    // Captured calls
    bool factoryResetCalled = false;
    bool driftCalled        = false;
    int driftDuration       = 0;
    bool getDecLimitsCalled = false;
    bool levelAvailable     = true;
    bool startupCalled      = false;
    bool shutdownCalled     = false;

    // Returned values
    float raSpd  = 100.5f;
    float decSpd = 200.25f;
    float altSpd = 12.5f;
    float azSpd  = 13.5f;
    meade::ExtraDecLimits decLimits {-30.5f, 45.5f};
    float speedCalibration     = 1.00125f;
    float remainingSafeTime    = 3.5f;
    float trackingSpeed        = 0.0041667f;
    int backlash               = 7;
    const char *autoHomeStates = "RA:Idle,DEC:Idle";
    meade::ExtraAzAltPositions azalt {123L, 456L};
    meade::ExtraStepperCoords targetCoords {1000L, 2000L};
    const char *stepperInfo  = "RA:TMC,DEC:TMC";
    const char *hardwareInfo = "MEGA,RAMPS";
    const char *logBuffer    = "abc";
    long raHomeOff           = -10L;
    long decHomeOff          = 20L;
    bool northern            = true;
    meade::ExtraHms hourAngle {3, 4, 5};
    meade::ExtraHms lst {6, 7, 8};
    const char *networkStatus = "WL,OAT,192.168.1.10";
    const char *otaState      = "UNSUPPORTED";
    bool otaConfirmResult     = false;
    int otaConfirmCalls       = 0;
    bool wifiHandlerResult    = true;
    int wifiStageCalls        = 0;
    int stagedWifiMode        = -1;
    oat::core::wifi::WifiField stagedWifiField {oat::core::wifi::WifiField::Hostname};
    std::string stagedWifiValue;
    int wifiApplyCalls            = 0;
    int wifiClearCalls            = 0;
    int stagedWifiSlot            = -1;
    int deletedWifiSlot           = -1;
    int wifiDiscardCalls          = 0;
    int readWifiSlot              = -1;
    const char *wifiSettingsReply = "2,STA_CONNECTED,NVS,OAT,192.168.1.10,4030,0,1";
    const char *wifiNetworkReply  = "4F4154,1";
    int wifiScanStarts            = 0;
    int readScanIndex             = -1;
    const char *wifiScanState     = "RUNNING";
    meade::ExtraPitchRoll refAngles {1.1f, 2.2f};
    meade::ExtraPitchRoll curAngles {3.3f, 4.4f};
    float gyroTemperature = 22.5f;

    // Captured Set arguments
    float setRaSpd             = 0.0f;
    float setDecSpd            = 0.0f;
    bool decLimitLowerPayload  = false;
    float decLimitLowerVal     = 0.0f;
    bool clearLowerCalled      = false;
    bool clearUpperCalled      = false;
    long setTrackingStepperPos = 0;
    bool setManualSlew         = false;
    int setBacklash            = 0;
    long setRaHomingOffset     = 0L;

    void onFactoryReset() override
    {
        factoryResetCalled = true;
    }
    void onDriftAlignment(int duration) override
    {
        driftCalled   = true;
        driftDuration = duration;
    }
    float onGetRaStepsPerDegree() override
    {
        return raSpd;
    }
    float onGetDecStepsPerDegree() override
    {
        return decSpd;
    }
    float onGetAltStepsPerDegree() override
    {
        return altSpd;
    }
    float onGetAzStepsPerDegree() override
    {
        return azSpd;
    }
    meade::ExtraDecLimits onGetDecLimits() override
    {
        getDecLimitsCalled = true;
        return decLimits;
    }
    float onGetTrackingSpeedCalibration() override
    {
        return speedCalibration;
    }
    float onGetRemainingSafeTime() override
    {
        return remainingSafeTime;
    }
    float onGetTrackingSpeed() override
    {
        return trackingSpeed;
    }
    int onGetBacklashSteps() override
    {
        return backlash;
    }
    const char *onGetAutoHomingStates() override
    {
        return autoHomeStates;
    }
    meade::ExtraAzAltPositions onGetAzAltPositions() override
    {
        return azalt;
    }
    meade::ExtraStepperCoords onGetTargetCoordinatePositions(float, float) override
    {
        return targetCoords;
    }
    const char *onGetStepperInfo() override
    {
        return stepperInfo;
    }
    const char *onGetMountHardwareInfo() override
    {
        return hardwareInfo;
    }
    const char *onGetLogBuffer() override
    {
        return logBuffer;
    }
    long onGetRaHomingOffset() override
    {
        return raHomeOff;
    }
    long onGetDecHomingOffset() override
    {
        return decHomeOff;
    }
    bool onGetHemisphere() override
    {
        return northern;
    }
    meade::ExtraHms onGetHourAngle() override
    {
        return hourAngle;
    }
    meade::ExtraHms onGetLocalSiderealTime() override
    {
        return lst;
    }
    const char *onGetNetworkStatus() override
    {
        return networkStatus;
    }
    const char *onGetOtaState() override
    {
        return otaState;
    }
    bool onConfirmOta() override
    {
        ++otaConfirmCalls;
        return otaConfirmResult;
    }
    bool onStageWifiMode(int mode) override
    {
        ++wifiStageCalls;
        stagedWifiMode = mode;
        return wifiHandlerResult;
    }
    bool onStageWifiValue(oat::core::wifi::WifiField field, const char *value) override
    {
        ++wifiStageCalls;
        stagedWifiSlot  = -1;
        stagedWifiField = field;
        stagedWifiValue = value;
        return wifiHandlerResult;
    }
    bool onStageWifiNetwork(int slot, oat::core::wifi::WifiField field, const char *value) override
    {
        ++wifiStageCalls;
        stagedWifiSlot  = slot;
        stagedWifiField = field;
        stagedWifiValue = value;
        return wifiHandlerResult;
    }
    bool onDeleteWifiNetwork(int slot) override
    {
        ++wifiStageCalls;
        deletedWifiSlot = slot;
        return wifiHandlerResult;
    }
    bool onDiscardWifiSettings() override
    {
        ++wifiDiscardCalls;
        return true;
    }
    const char *onGetWifiSettings() override
    {
        return wifiSettingsReply;
    }
    const char *onGetWifiNetwork(int slot) override
    {
        readWifiSlot = slot;
        return wifiNetworkReply;
    }
    bool onStartWifiScan() override
    {
        ++wifiScanStarts;
        return wifiHandlerResult;
    }
    const char *onGetWifiScanState() override
    {
        return wifiScanState;
    }
    const char *onGetWifiScanEntry(int index) override
    {
        readScanIndex = index;
        return index < 3 ? "4F4154,-61,0" : nullptr;
    }
    bool onApplyWifiSettings() override
    {
        ++wifiApplyCalls;
        return wifiHandlerResult;
    }
    bool onClearWifiSettings() override
    {
        ++wifiClearCalls;
        return wifiHandlerResult;
    }

    void onSetRaStepsPerDegree(float v) override
    {
        setRaSpd = v;
    }
    void onSetDecStepsPerDegree(float v) override
    {
        setDecSpd = v;
    }
    void onSetAzStepsPerDegree(float) override
    {
    }
    void onSetAltStepsPerDegree(float) override
    {
    }
    void onSetDecLimitLower(bool havePayload, float value) override
    {
        decLimitLowerPayload = havePayload;
        decLimitLowerVal     = value;
    }
    void onSetDecLimitUpper(bool, float) override
    {
    }
    void onClearDecLimitLower() override
    {
        clearLowerCalled = true;
    }
    void onClearDecLimitUpper() override
    {
        clearUpperCalled = true;
    }
    void onSetTrackingSpeedCalibration(float) override
    {
    }
    void onSetTrackingStepperPosition(long v) override
    {
        setTrackingStepperPos = v;
    }
    void onSetManualSlewMode(bool enable) override
    {
        setManualSlew = enable;
    }
    void onSetRaManualSpeed(float) override
    {
    }
    void onSetDecManualSpeed(float) override
    {
    }
    void onSetBacklashCorrection(int v) override
    {
        setBacklash = v;
    }
    void onSetRaHomingOffset(long v) override
    {
        setRaHomingOffset = v;
    }
    void onSetDecHomingOffset(long) override
    {
    }

    bool onLevelIsAvailable() override
    {
        return levelAvailable;
    }
    meade::ExtraPitchRoll onLevelGetReferenceAngles() override
    {
        return refAngles;
    }
    meade::ExtraPitchRoll onLevelGetCurrentAngles() override
    {
        return curAngles;
    }
    float onLevelGetTemperature() override
    {
        return gyroTemperature;
    }
    void onLevelSetReferencePitch(float) override
    {
    }
    void onLevelSetReferenceRoll(float) override
    {
    }
    void onLevelStartup() override
    {
        startupCalled = true;
    }
    void onLevelShutdown() override
    {
        shutdownCalled = true;
    }
};

const char *dispatch(const char *suffix, FakeExtra &h)
{
    static meade::MeadeResponse last;
    last.clear();
    meade::handleMeadeExtra(last, suffix, h);
    return last.c_str();
}

}  // namespace

// ---- Family-level -----------------------------------------------------------

TEST(MeadeExtra, factory_reset_emits_one_terminator_and_calls_handler)
{
    FakeExtra h;
    EXPECT_STREQ("1#", dispatch("FR", h));
    EXPECT_TRUE(h.factoryResetCalled);
}

TEST(MeadeExtra, drift_alignment_emits_empty_and_passes_duration_minus_three)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("D5", h));
    EXPECT_TRUE(h.driftCalled);
    EXPECT_EQ(2, h.driftDuration);
}

TEST(MeadeExtra, unknown_family_emits_empty)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("Z", h));
}

TEST(MeadeExtra, empty_suffix_emits_empty)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("", h));
}

// ---- Get leaves -------------------------------------------------------------

TEST(MeadeExtra, get_ra_steps_per_degree_numeric_float_one_decimal)
{
    FakeExtra h;
    EXPECT_STREQ("100.5#", dispatch("GR", h));
}

TEST(MeadeExtra, get_dec_limit_both_pipe_pair)
{
    FakeExtra h;
    EXPECT_STREQ("-30.5|45.5#", dispatch("GDL", h));
    EXPECT_TRUE(h.getDecLimitsCalled);
}

TEST(MeadeExtra, get_dec_limit_lower_only_uses_lo_value)
{
    FakeExtra h;
    EXPECT_STREQ("-30.5#", dispatch("GDLL", h));
}

TEST(MeadeExtra, get_dec_limit_upper_only_uses_hi_value)
{
    FakeExtra h;
    EXPECT_STREQ("45.5#", dispatch("GDLU", h));
}

TEST(MeadeExtra, get_dec_limit_invalid_variant_fixed_false)
{
    FakeExtra h;
    EXPECT_STREQ("0#", dispatch("GDLQ", h));
}

TEST(MeadeExtra, get_dec_parking_fixed_false)
{
    FakeExtra h;
    EXPECT_STREQ("0#", dispatch("GDP", h));
}

TEST(MeadeExtra, get_backlash_steps_int)
{
    FakeExtra h;
    EXPECT_STREQ("7#", dispatch("GB", h));
}

TEST(MeadeExtra, get_az_alt_positions_long_pair_pipe)
{
    FakeExtra h;
    EXPECT_STREQ("123|456#", dispatch("GAA", h));
}

TEST(MeadeExtra, get_target_coordinate_positions_parses_payload)
{
    FakeExtra h;
    EXPECT_STREQ("1000|2000#", dispatch("GC10.5*-20.0", h));
}

TEST(MeadeExtra, get_target_coordinate_positions_malformed_emits_empty)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("GC", h));
}

TEST(MeadeExtra, get_auto_homing_states_text)
{
    FakeExtra h;
    EXPECT_STREQ("RA:Idle,DEC:Idle#", dispatch("GAH", h));
}

TEST(MeadeExtra, get_log_buffer_literal_no_terminator)
{
    FakeExtra h;
    EXPECT_STREQ("abc", dispatch("GO", h));
}

TEST(MeadeExtra, get_ra_homing_offset_long)
{
    FakeExtra h;
    EXPECT_STREQ("-10#", dispatch("GHR", h));
}

TEST(MeadeExtra, get_hemisphere_returns_hemisphere_format)
{
    FakeExtra h;
    h.northern = true;
    EXPECT_STREQ("N#", dispatch("GHS", h));
}

TEST(MeadeExtra, get_hour_angle_compact_hms)
{
    FakeExtra h;
    EXPECT_STREQ("030405#", dispatch("GH", h));
}

TEST(MeadeExtra, get_local_sidereal_time_compact_hms)
{
    FakeExtra h;
    EXPECT_STREQ("060708#", dispatch("GL", h));
}

TEST(MeadeExtra, get_network_status_text)
{
    FakeExtra h;
    EXPECT_STREQ("WL,OAT,192.168.1.10#", dispatch("GN", h));
}

TEST(MeadeExtra, get_ota_state_does_not_confirm_trial)
{
    FakeExtra h;
    h.otaState = "app1,PENDING_VERIFY,1";
    EXPECT_STREQ("app1,PENDING_VERIFY,1#", dispatch("GOTA", h));
    EXPECT_EQ(0, h.otaConfirmCalls);
}

TEST(MeadeExtra, ota_unsupported_responses)
{
    FakeExtra h;
    EXPECT_STREQ("UNSUPPORTED#", dispatch("GOTA", h));
    EXPECT_STREQ("0#", dispatch("SOTA", h));
    EXPECT_EQ(1, h.otaConfirmCalls);
}

TEST(MeadeExtra, confirm_ota_reports_success)
{
    FakeExtra h;
    h.otaConfirmResult = true;
    EXPECT_STREQ("1#", dispatch("SOTA", h));
    EXPECT_EQ(1, h.otaConfirmCalls);
}

TEST(MeadeExtra, malformed_ota_commands_do_not_confirm)
{
    FakeExtra h;
    h.otaConfirmResult = true;
    EXPECT_STREQ("", dispatch("SOTA1", h));
    EXPECT_STREQ("", dispatch("SOTAx", h));
    EXPECT_STREQ("", dispatch("GOTAx", h));
    EXPECT_EQ(0, h.otaConfirmCalls);
}

// ---- :XGM# (mount hardware info) — response capacity regression -------------
//
// MeadeResponse capacity was raised 64 -> 128 (#297): the realistic :XGM#
// payload is longer than 64 bytes and used to overflow/truncate. These tests
// pin that a long-but-realistic payload round-trips intact, and that an
// over-capacity payload truncates safely without overrunning the buffer.

TEST(MeadeExtra, get_mount_hardware_info_long_payload_not_truncated)
{
    // Full-featured realistic :XGM# payload — longer than the old 64-byte
    // capacity, still within the current 128-byte capacity.
    static const char info[] = "Mega,NEMA|16|4096,NEMA|16|4096,AUTO_AZ_ALT,NO_GYRO,LCD_JOY_I2C_SSD1306,"
                               "INFO_I2C_SSD1306_128x64,FOC,HSAH,HSAV,ENDSW_RA_DEC";
    ASSERT_GT(sizeof(info) - 1, meade::MeadeResponse::Capacity / 2);

    FakeExtra h;
    h.hardwareInfo = info;

    meade::MeadeResponse r;
    meade::handleMeadeExtra(r, "GM", h);

    const std::string expected = std::string(info) + "#";
    EXPECT_STREQ(expected.c_str(), r.c_str());
    EXPECT_EQ(expected.size(), r.length());
    EXPECT_EQ('\0', r.buffer()[r.length()]);
}

TEST(MeadeExtra, get_mount_hardware_info_oversized_payload_truncates_safely)
{
    // Far beyond capacity — must stay NUL-terminated and capped, never overrun.
    const std::string huge(meade::MeadeResponse::Capacity * 2, 'X');
    FakeExtra h;
    h.hardwareInfo = huge.c_str();

    meade::MeadeResponse r;
    meade::handleMeadeExtra(r, "GM", h);

    EXPECT_LT(r.length(), meade::MeadeResponse::Capacity);
    EXPECT_EQ('\0', r.buffer()[r.length()]);
    EXPECT_EQ('\0', r.buffer()[meade::MeadeResponse::Capacity - 1]);
    // A full response still ends with the terminator, so the client does not wait for it.
    ASSERT_GT(r.length(), 0u);
    EXPECT_EQ('#', r.buffer()[r.length() - 1]);
    for (size_t i = 0; i + 1 < r.length(); ++i)
    {
        EXPECT_EQ('X', r.buffer()[i]);
    }
}

// ---- Set leaves -------------------------------------------------------------

TEST(MeadeExtra, set_ra_steps_per_degree_emits_empty_and_captures_value)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SR123.5", h));
    EXPECT_FLOAT_EQ(123.5f, h.setRaSpd);
}

TEST(MeadeExtra, set_dec_steps_per_degree_zero_value_skipped)
{
    FakeExtra h;
    h.setDecSpd = -1.0f;
    EXPECT_STREQ("", dispatch("SD0", h));
    // Legacy: only positive values are committed; sentinel stays unchanged.
    EXPECT_FLOAT_EQ(-1.0f, h.setDecSpd);
}

TEST(MeadeExtra, set_dec_limit_lower_with_payload)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SDLL-25.5", h));
    EXPECT_TRUE(h.decLimitLowerPayload);
    EXPECT_FLOAT_EQ(-25.5f, h.decLimitLowerVal);
}

TEST(MeadeExtra, set_dec_limit_lower_without_payload_uses_current_position)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SDLL", h));
    EXPECT_FALSE(h.decLimitLowerPayload);
}

TEST(MeadeExtra, set_dec_limit_lower_clear_invokes_clear)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SDLl", h));
    EXPECT_TRUE(h.clearLowerCalled);
}

TEST(MeadeExtra, set_manual_slew_mode_one_enables)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SM1", h));
    EXPECT_TRUE(h.setManualSlew);
}

TEST(MeadeExtra, set_manual_slew_mode_zero_disables)
{
    FakeExtra h;
    h.setManualSlew = true;
    EXPECT_STREQ("", dispatch("SM0", h));
    EXPECT_FALSE(h.setManualSlew);
}

TEST(MeadeExtra, set_backlash_correction_captures_int)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SB42", h));
    EXPECT_EQ(42, h.setBacklash);
}

TEST(MeadeExtra, set_dec_parking_is_no_op_but_emits_empty)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SDP", h));
}

// ---- Level leaves -----------------------------------------------------------

TEST(MeadeExtra, level_unavailable_returns_zero_terminator)
{
    FakeExtra h;
    h.levelAvailable = false;
    EXPECT_STREQ("0#", dispatch("LGC", h));
    EXPECT_FALSE(h.startupCalled);
}

TEST(MeadeExtra, level_startup_returns_one_terminator_when_available)
{
    FakeExtra h;
    h.levelAvailable = true;
    EXPECT_STREQ("1#", dispatch("L1", h));
    EXPECT_TRUE(h.startupCalled);
}

TEST(MeadeExtra, level_shutdown_returns_one_terminator_when_available)
{
    FakeExtra h;
    h.levelAvailable = true;
    EXPECT_STREQ("1#", dispatch("L0", h));
    EXPECT_TRUE(h.shutdownCalled);
}

TEST(MeadeExtra, level_get_temperature_numeric_float_when_available)
{
    FakeExtra h;
    h.levelAvailable  = true;
    h.gyroTemperature = 23.5f;
    EXPECT_STREQ("23.5#", dispatch("LGT", h));
}

// ---- :XSW...# (Wi-Fi settings) ------------------------------------------------
//
// Expected hex strings are written by hand from the ASCII table, not produced by the code under test.

namespace
{
std::string repeat(const char *text, int count)
{
    std::string result;
    for (int i = 0; i < count; ++i)
    {
        result += text;
    }
    return result;
}

// Full path from the wire: parse the command, then dispatch its payload.
const char *dispatchWire(const std::string &command, FakeExtra &h)
{
    static meade::MeadeResponse last;
    last.clear();
    meade::MeadeParseResult parsed;
    if (meade::parseMeadeCommand(command.c_str(), parsed))
    {
        meade::handleMeadeExtra(last, parsed.payload.c_str(), h);
    }
    return last.c_str();
}
}  // namespace

TEST(MeadeExtra, wifi_mode_valid_digits_are_staged)
{
    FakeExtra h;
    EXPECT_STREQ("1#", dispatch("SWM2", h));
    EXPECT_EQ(2, h.stagedWifiMode);
    EXPECT_STREQ("1#", dispatch("SWM3", h));
    EXPECT_EQ(3, h.stagedWifiMode);
}

TEST(MeadeExtra, wifi_mode_invalid_is_refused_without_staging)
{
    FakeExtra h;
    EXPECT_STREQ("0#", dispatch("SWM4", h));
    EXPECT_STREQ("0#", dispatch("SWM", h));
    EXPECT_STREQ("0#", dispatch("SWM12", h));
    EXPECT_STREQ("0#", dispatch("SWMx", h));
    EXPECT_EQ(0, h.wifiStageCalls);
}

TEST(MeadeExtra, wifi_ssid_with_special_characters_is_decoded)
{
    FakeExtra h;
    // "My Net#1"
    EXPECT_STREQ("1#", dispatch("SWS3,4D79204E65742331", h));
    EXPECT_EQ(3, h.stagedWifiSlot);
    EXPECT_EQ(oat::core::wifi::WifiField::StationSsid, h.stagedWifiField);
    EXPECT_EQ("My Net#1", h.stagedWifiValue);
}

TEST(MeadeExtra, wifi_lowercase_hex_is_accepted)
{
    FakeExtra h;
    // "OAT"
    EXPECT_STREQ("1#", dispatch("SWH4f4154", h));
    EXPECT_EQ(oat::core::wifi::WifiField::Hostname, h.stagedWifiField);
    EXPECT_EQ("OAT", h.stagedWifiValue);
}

TEST(MeadeExtra, wifi_station_key_with_colon_is_decoded)
{
    FakeExtra h;
    // "pass:word"
    EXPECT_STREQ("1#", dispatch("SWK0,706173733A776F7264", h));
    EXPECT_EQ(0, h.stagedWifiSlot);
    EXPECT_EQ(oat::core::wifi::WifiField::StationKey, h.stagedWifiField);
    EXPECT_EQ("pass:word", h.stagedWifiValue);
}

TEST(MeadeExtra, wifi_empty_station_key_means_open_network)
{
    FakeExtra h;
    h.stagedWifiValue = "unchanged";
    EXPECT_STREQ("1#", dispatch("SWK4,", h));
    EXPECT_EQ(4, h.stagedWifiSlot);
    EXPECT_EQ(oat::core::wifi::WifiField::StationKey, h.stagedWifiField);
    EXPECT_EQ("", h.stagedWifiValue);
}

TEST(MeadeExtra, wifi_access_point_key_must_be_8_to_63_characters)
{
    FakeExtra h;
    EXPECT_STREQ("0#", dispatch("SWP", h));                // empty: open AP not allowed
    EXPECT_STREQ("0#", dispatch("SWP61626364656667", h));  // "abcdefg", 7 characters
    EXPECT_EQ(0, h.wifiStageCalls);
    EXPECT_STREQ("1#", dispatch("SWP6162636465666768", h));  // "abcdefgh", 8 characters
    EXPECT_EQ(oat::core::wifi::WifiField::AccessPointKey, h.stagedWifiField);
    EXPECT_EQ("abcdefgh", h.stagedWifiValue);
    EXPECT_STREQ("1#", dispatch(("SWP" + repeat("61", 63)).c_str(), h));
    EXPECT_EQ(std::string(63, 'a'), h.stagedWifiValue);
    EXPECT_STREQ("0#", dispatch(("SWP" + repeat("61", 64)).c_str(), h));
    EXPECT_EQ(2, h.wifiStageCalls);
}

TEST(MeadeExtra, wifi_station_key_of_1_to_7_characters_is_refused)
{
    FakeExtra h;
    EXPECT_STREQ("0#", dispatch("SWK0,61", h));
    EXPECT_STREQ("0#", dispatch("SWK0,61626364656667", h));
    EXPECT_EQ(0, h.wifiStageCalls);
}

TEST(MeadeExtra, wifi_malformed_hex_is_refused)
{
    FakeExtra h;
    EXPECT_STREQ("0#", dispatch("SWS0,616", h));                            // odd number of digits
    EXPECT_STREQ("0#", dispatch("SWS0,6G", h));                             // not a hex digit
    EXPECT_STREQ("0#", dispatch("SWS0,410042", h));                         // NUL byte
    EXPECT_STREQ("0#", dispatch("SWS0,", h));                               // empty SSID
    EXPECT_STREQ("0#", dispatch(("SWS0," + repeat("41", 33)).c_str(), h));  // 33 bytes
    EXPECT_STREQ("0#", dispatch("SWZ41", h));                               // unknown field
    EXPECT_EQ(0, h.wifiStageCalls);
}

TEST(MeadeExtra, wifi_hostname_rules)
{
    FakeExtra h;
    EXPECT_STREQ("1#", dispatch("SWH4F41542D31", h));  // "OAT-1"
    EXPECT_EQ("OAT-1", h.stagedWifiValue);
    EXPECT_STREQ("0#", dispatch("SWH2D4F4154", h));  // "-OAT"
    EXPECT_STREQ("0#", dispatch("SWH4F41542D", h));  // "OAT-"
    EXPECT_STREQ("0#", dispatch("SWH4F2054", h));    // "O T"
    EXPECT_EQ(1, h.wifiStageCalls);
}

TEST(MeadeExtra, wifi_apply_and_clear_pass_the_handler_result)
{
    FakeExtra h;
    EXPECT_STREQ("1#", dispatch("SWA", h));
    EXPECT_STREQ("1#", dispatch("SWC", h));
    h.wifiHandlerResult = false;
    EXPECT_STREQ("0#", dispatch("SWA", h));
    EXPECT_STREQ("0#", dispatch("SWC", h));
    EXPECT_EQ(2, h.wifiApplyCalls);
    EXPECT_EQ(2, h.wifiClearCalls);
}

TEST(MeadeExtra, wifi_malformed_apply_and_clear_do_nothing)
{
    FakeExtra h;
    EXPECT_STREQ("0#", dispatch("SWA1", h));
    EXPECT_STREQ("0#", dispatch("SWCx", h));
    EXPECT_STREQ("0#", dispatch("SW", h));
    EXPECT_EQ(0, h.wifiApplyCalls);
    EXPECT_EQ(0, h.wifiClearCalls);
}

TEST(MeadeExtra, wifi_longest_key_fits_through_the_parser)
{
    // ":XSWK4," + 126 hex digits + "#" = 134 characters, the longest valid command.
    FakeExtra h;
    EXPECT_STREQ("1#", dispatchWire(":XSWK4," + repeat("62", 63) + "#", h));
    EXPECT_EQ(4, h.stagedWifiSlot);
    EXPECT_EQ(std::string(63, 'b'), h.stagedWifiValue);
}

TEST(MeadeExtra, wifi_overlong_value_cut_by_the_parser_is_refused)
{
    // The parser cuts long commands; a cut value must not be stored as a shorter key or SSID.
    FakeExtra h;
    EXPECT_STREQ("0#", dispatchWire(":XSWK0," + repeat("62", 64) + "#", h));
    EXPECT_STREQ("0#", dispatchWire(":XSWK0," + repeat("62", 70) + "#", h));
    EXPECT_STREQ("0#", dispatchWire(":XSWK0," + repeat("62", 200) + "#", h));
    EXPECT_STREQ("0#", dispatchWire(":XSWS0," + repeat("41", 200) + "#", h));
    EXPECT_EQ(0, h.wifiStageCalls);
}

TEST(MeadeExtra, wifi_network_commands_need_a_slot_0_to_4_and_a_comma)
{
    FakeExtra h;
    EXPECT_STREQ("0#", dispatch("SWS5,41", h));   // slot 5
    EXPECT_STREQ("0#", dispatch("SWS41", h));     // no slot
    EXPECT_STREQ("0#", dispatch("SWS0", h));      // no comma
    EXPECT_STREQ("0#", dispatch("SWS,41", h));    // no slot digit
    EXPECT_STREQ("0#", dispatch("SWS10,41", h));  // two digits
    EXPECT_STREQ("0#", dispatch("SWK5,", h));
    EXPECT_STREQ("0#", dispatch("SWKx,", h));
    EXPECT_EQ(0, h.wifiStageCalls);
}

TEST(MeadeExtra, wifi_access_point_key_and_hostname_take_no_slot)
{
    FakeExtra h;
    EXPECT_STREQ("1#", dispatch("SWP6162636465666768", h));
    EXPECT_EQ(-1, h.stagedWifiSlot);
    EXPECT_STREQ("0#", dispatch("SWH0,4F4154", h));  // ',' is not a hex digit
}

TEST(MeadeExtra, wifi_delete_takes_one_slot_digit)
{
    FakeExtra h;
    EXPECT_STREQ("1#", dispatch("SWD4", h));
    EXPECT_EQ(4, h.deletedWifiSlot);
    EXPECT_STREQ("0#", dispatch("SWD5", h));
    EXPECT_STREQ("0#", dispatch("SWD", h));
    EXPECT_STREQ("0#", dispatch("SWD01", h));
    EXPECT_EQ(1, h.wifiStageCalls);
}

TEST(MeadeExtra, wifi_discard_replies_1)
{
    FakeExtra h;
    EXPECT_STREQ("1#", dispatch("SWX", h));
    EXPECT_EQ(1, h.wifiDiscardCalls);
    EXPECT_STREQ("0#", dispatch("SWX1", h));
    EXPECT_EQ(1, h.wifiDiscardCalls);
}

TEST(MeadeExtra, wifi_settings_reply_is_framed)
{
    FakeExtra h;
    EXPECT_STREQ("2,STA_CONNECTED,NVS,OAT,192.168.1.10,4030,0,1#", dispatchWire(":XGWS#", h));
}

TEST(MeadeExtra, wifi_network_read_takes_a_slot_0_to_4)
{
    FakeExtra h;
    EXPECT_STREQ("4F4154,1#", dispatchWire(":XGWN2#", h));
    EXPECT_EQ(2, h.readWifiSlot);
    h.readWifiSlot = -1;
    EXPECT_STREQ("0#", dispatchWire(":XGWN5#", h));
    EXPECT_STREQ("0#", dispatchWire(":XGWN#", h));
    EXPECT_STREQ("0#", dispatchWire(":XGWN12#", h));
    EXPECT_EQ(-1, h.readWifiSlot);
}

TEST(MeadeExtra, wifi_scan_start_passes_the_handler_result)
{
    FakeExtra h;
    EXPECT_STREQ("1#", dispatch("SWL", h));
    h.wifiHandlerResult = false;
    EXPECT_STREQ("0#", dispatch("SWL", h));
    EXPECT_STREQ("0#", dispatch("SWL1", h));
    EXPECT_EQ(2, h.wifiScanStarts);
}

TEST(MeadeExtra, wifi_scan_state_is_framed)
{
    FakeExtra h;
    EXPECT_STREQ("RUNNING#", dispatchWire(":XGWL#", h));
    h.wifiScanState = "12";
    EXPECT_STREQ("12#", dispatchWire(":XGWL#", h));
}

TEST(MeadeExtra, wifi_scan_entry_takes_one_or_two_digits)
{
    FakeExtra h;
    EXPECT_STREQ("4F4154,-61,0#", dispatchWire(":XGWL2#", h));
    EXPECT_EQ(2, h.readScanIndex);
    EXPECT_STREQ("4F4154,-61,0#", dispatchWire(":XGWL01#", h));
    EXPECT_EQ(1, h.readScanIndex);
    EXPECT_STREQ("0#", dispatchWire(":XGWL19#", h));  // the handler has no entry 19
    EXPECT_EQ(19, h.readScanIndex);
    h.readScanIndex = -1;
    EXPECT_STREQ("0#", dispatchWire(":XGWL123#", h));
    EXPECT_STREQ("0#", dispatchWire(":XGWLx#", h));
    EXPECT_STREQ("0#", dispatchWire(":XGWL1x#", h));
    EXPECT_EQ(-1, h.readScanIndex);
}
