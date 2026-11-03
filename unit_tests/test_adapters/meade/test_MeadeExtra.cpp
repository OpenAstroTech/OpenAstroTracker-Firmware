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

#include "adapters/meade/MeadeParser.hpp"

namespace meade = oat::adapters::meade;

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
    bool decLimitUpperPayload  = false;
    float decLimitUpperVal     = 0.0f;
    long setDecHomingOffset    = 0L;
    float setAzSpd             = 0.0f;
    float setAltSpd            = 0.0f;
    float setSpeedCalibration  = 0.0f;
    float setRaManualSpeed     = 0.0f;
    float setDecManualSpeed    = 0.0f;
    float setRefPitch          = 0.0f;
    float setRefRoll           = 0.0f;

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

    void onSetRaStepsPerDegree(float v) override
    {
        setRaSpd = v;
    }
    void onSetDecStepsPerDegree(float v) override
    {
        setDecSpd = v;
    }
    void onSetAzStepsPerDegree(float v) override
    {
        setAzSpd = v;
    }
    void onSetAltStepsPerDegree(float v) override
    {
        setAltSpd = v;
    }
    void onSetDecLimitLower(bool havePayload, float value) override
    {
        decLimitLowerPayload = havePayload;
        decLimitLowerVal     = value;
    }
    void onSetDecLimitUpper(bool havePayload, float value) override
    {
        decLimitUpperPayload = havePayload;
        decLimitUpperVal     = value;
    }
    void onClearDecLimitLower() override
    {
        clearLowerCalled = true;
    }
    void onClearDecLimitUpper() override
    {
        clearUpperCalled = true;
    }
    void onSetTrackingSpeedCalibration(float v) override
    {
        setSpeedCalibration = v;
    }
    void onSetTrackingStepperPosition(long v) override
    {
        setTrackingStepperPos = v;
    }
    void onSetManualSlewMode(bool enable) override
    {
        setManualSlew = enable;
    }
    void onSetRaManualSpeed(float v) override
    {
        setRaManualSpeed = v;
    }
    void onSetDecManualSpeed(float v) override
    {
        setDecManualSpeed = v;
    }
    void onSetBacklashCorrection(int v) override
    {
        setBacklash = v;
    }
    void onSetRaHomingOffset(long v) override
    {
        setRaHomingOffset = v;
    }
    void onSetDecHomingOffset(long v) override
    {
        setDecHomingOffset = v;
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
    void onLevelSetReferencePitch(float v) override
    {
        setRefPitch = v;
    }
    void onLevelSetReferenceRoll(float v) override
    {
        setRefRoll = v;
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
    for (size_t i = 0; i < r.length(); ++i)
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

// ---- Get leaves that a host polls but nothing covered -------------------------

TEST(MeadeExtra, get_dec_steps_per_degree_numeric_float_one_decimal)
{
    FakeExtra h;
    h.decSpd = 200.25f;
    EXPECT_STREQ("200.3#", dispatch("GD", h));
}

TEST(MeadeExtra, get_tracking_speed_calibration_keeps_five_decimals)
{
    FakeExtra h;
    h.speedCalibration = 1.00125f;
    EXPECT_STREQ("1.00125#", dispatch("GS", h));
}

TEST(MeadeExtra, get_remaining_safe_time_keeps_seven_decimals)
{
    FakeExtra h;
    h.remainingSafeTime = 3.5f;
    EXPECT_STREQ("3.5000000#", dispatch("GST", h));
}

TEST(MeadeExtra, get_tracking_speed_keeps_seven_decimals)
{
    FakeExtra h;
    h.trackingSpeed = 0.0041667f;
    EXPECT_STREQ("0.0041667#", dispatch("GT", h));
}

TEST(MeadeExtra, get_az_steps_per_degree_numeric_float_one_decimal)
{
    FakeExtra h;
    h.azSpd = 13.5f;
    EXPECT_STREQ("13.5#", dispatch("GZ", h));
}

TEST(MeadeExtra, get_dec_homing_offset_is_a_long)
{
    FakeExtra h;
    h.decHomeOff = -42L;
    EXPECT_STREQ("-42#", dispatch("GHD", h));
}

TEST(MeadeExtra, get_stepper_info_is_framed_text)
{
    FakeExtra h;
    h.stepperInfo = "RA:TMC,DEC:TMC";
    EXPECT_STREQ("RA:TMC,DEC:TMC#", dispatch("GMS", h));
}

// ---- Set leaves that a host writes but nothing covered -----------------------

TEST(MeadeExtra, set_dec_limit_upper_passes_payload_and_value)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SDLU45.5", h));
    EXPECT_TRUE(h.decLimitUpperPayload);
    EXPECT_FLOAT_EQ(45.5f, h.decLimitUpperVal);
}

TEST(MeadeExtra, set_dec_limit_upper_without_payload_reports_none)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SDLU", h));
    EXPECT_FALSE(h.decLimitUpperPayload);
    EXPECT_FLOAT_EQ(0.0f, h.decLimitUpperVal);
}

TEST(MeadeExtra, set_ra_homing_offset_parses_a_signed_long)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SHR-317", h));
    EXPECT_EQ(-317L, h.setRaHomingOffset);
}

TEST(MeadeExtra, set_dec_homing_offset_parses_a_signed_long)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SHD88", h));
    EXPECT_EQ(88L, h.setDecHomingOffset);
}

TEST(MeadeExtra, set_dec_steps_per_degree_ignores_non_positive_values)
{
    FakeExtra h;

    EXPECT_STREQ("", dispatch("SD0", h));
    EXPECT_FLOAT_EQ(0.0f, h.setDecSpd) << "a zero rate would stop the axis";

    EXPECT_STREQ("", dispatch("SD12.5", h));
    EXPECT_FLOAT_EQ(12.5f, h.setDecSpd);
}

TEST(MeadeExtra, set_az_and_alt_steps_per_degree_reach_their_handlers)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SA31.5", h));
    EXPECT_FLOAT_EQ(31.5f, h.setAzSpd);
    EXPECT_STREQ("", dispatch("SL41.5", h));
    EXPECT_FLOAT_EQ(41.5f, h.setAltSpd);
}

TEST(MeadeExtra, set_tracking_speed_calibration_reaches_its_handler)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SS1.002", h));
    EXPECT_FLOAT_EQ(1.002f, h.setSpeedCalibration);
}

TEST(MeadeExtra, set_tracking_stepper_position_parses_a_long)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("ST1234", h));
    EXPECT_EQ(1234L, h.setTrackingStepperPos);
}

TEST(MeadeExtra, set_manual_slew_mode_reads_a_boolean_digit)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SM1", h));
    EXPECT_TRUE(h.setManualSlew);
    EXPECT_STREQ("", dispatch("SM0", h));
    EXPECT_FALSE(h.setManualSlew);
}

TEST(MeadeExtra, set_manual_axis_speeds_reach_their_handlers)
{
    FakeExtra h;
    EXPECT_STREQ("", dispatch("SX0.75", h));
    EXPECT_FLOAT_EQ(0.75f, h.setRaManualSpeed);
    EXPECT_STREQ("", dispatch("SY-0.25", h));
    EXPECT_FLOAT_EQ(-0.25f, h.setDecManualSpeed);
}

// ---- Level leaves that a host polls -----------------------------------------

TEST(MeadeExtra, level_current_angles_are_two_angles_in_one_frame)
{
    FakeExtra h;
    h.levelAvailable = true;
    h.curAngles      = {3.3f, -4.4f};
    EXPECT_STREQ("3.3000,-4.4000#", dispatch("LGC", h));
}

TEST(MeadeExtra, level_set_reference_angles_echo_success)
{
    FakeExtra h;
    h.levelAvailable = true;
    EXPECT_STREQ("1#", dispatch("LSP1.5", h));
    EXPECT_FLOAT_EQ(1.5f, h.setRefPitch);
    EXPECT_STREQ("1#", dispatch("LSR-2.5", h));
    EXPECT_FLOAT_EQ(-2.5f, h.setRefRoll);
}

TEST(MeadeExtra, level_unknown_leaf_echoes_the_request_with_an_l_prefix)
{
    // The echo is the whole `:X` suffix with the X replaced, so the host can tell which of its
    // requests the firmware did not understand.
    FakeExtra h;
    h.levelAvailable = true;
    EXPECT_STREQ("Unknown Level command: XLQZ9#", dispatch("LQZ9", h));
}
