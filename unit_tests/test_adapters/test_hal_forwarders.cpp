#include <gtest/gtest.h>

#include "adapters/TinyGpsAdapter.hpp"
#include "adapters/Tmc2209Driver.hpp"
#include "hal/IGnssReceiver.hpp"
#include "hal/ITmcDriver.hpp"

// `Tmc2209Driver` and `TinyGpsAdapter` are forwarders: the vendor library lives in `hal/`, so
// these two can be host-tested against the capability they wrap. That is the property that makes
// the adapter layer framework-free, so it is worth pinning the forwarding itself.

namespace
{

/// Records every register write and answers the two readable fields.
class RecordingTmcDriver final : public oat::hal::ITmcDriver
{
  public:
    void begin() override
    {
        began = true;
    }

    void beginSerial(uint32_t baudRate) override
    {
        serialBaudRate = baudRate;
    }

    bool testConnection() override
    {
        return connectionAnswers;
    }

    void microsteps(uint16_t value) override
    {
        microstepsValue = value;
    }

    void rms_current(uint16_t milliamps) override
    {
        rmsCurrent = milliamps;
    }

    void rms_current(uint16_t milliamps, float holdMultiplier) override
    {
        rmsCurrent     = milliamps;
        holdMultiplierValue = holdMultiplier;
    }

    void toff(uint8_t value) override
    {
        toffValue = value;
    }

    void blank_time(uint8_t value) override
    {
        blankTime = value;
    }

    void vsense(bool value) override
    {
        vsenseValue = value;
    }

    void semin(uint8_t value) override
    {
        seminValue = value;
    }

    void iholddelay(uint8_t value) override
    {
        iholdDelay = value;
    }

    void TPOWERDOWN(uint8_t value) override
    {
        powerDown = value;
    }

    void TCOOLTHRS(uint32_t value) override
    {
        coolThresholds = value;
    }

    void SGTHRS(uint8_t value) override
    {
        stallGuardThreshold = value;
    }

    void en_spreadCycle(bool value) override
    {
        spreadCycle = value;
    }

    void pdn_disable(bool value) override
    {
        pdnDisabled = value;
    }

    void mstep_reg_select(bool value) override
    {
        mstepRegisterSelect = value;
    }

    void I_scale_analog(bool value) override
    {
        scaleAnalog = value;
    }

    void fclktrim(uint8_t value) override
    {
        clockTrim = value;
    }

    void VACTUAL(int32_t value) override
    {
        velocity = value;
    }

    void shaft(bool value) override
    {
        shaftValue = value;
    }

    uint16_t rms_current() override
    {
        return rmsCurrentReadback;
    }

    uint16_t cs_actual() override
    {
        return csActual;
    }

    bool vsense() override
    {
        return vsenseReadback;
    }

    bool began                  = false;
    uint32_t serialBaudRate     = 0;
    bool connectionAnswers      = true;
    uint16_t microstepsValue    = 0;
    uint16_t rmsCurrent         = 0;
    float holdMultiplierValue   = 0.0f;
    uint8_t toffValue           = 0;
    uint8_t blankTime           = 0;
    bool vsenseValue            = false;
    uint8_t seminValue          = 0;
    uint8_t iholdDelay          = 0;
    uint8_t powerDown           = 0;
    uint32_t coolThresholds     = 0;
    uint8_t stallGuardThreshold = 0;
    bool spreadCycle            = false;
    bool pdnDisabled            = false;
    bool mstepRegisterSelect    = false;
    bool scaleAnalog            = false;
    uint8_t clockTrim           = 0;
    int32_t velocity            = 0;
    bool shaftValue             = false;
    uint16_t rmsCurrentReadback = 0;
    uint16_t csActual           = 0;
    bool vsenseReadback         = false;
};

class StubGnssReceiver final : public oat::hal::IGnssReceiver
{
  public:
    void poll() override
    {
        polls++;
    }

    bool hasLocation() override
    {
        return locationValid;
    }

    oat::types::GpsFix fix() override
    {
        return currentFix;
    }

    uint32_t polls     = 0;
    bool locationValid = false;
    oat::types::GpsFix currentFix {};
};

}  // namespace

TEST(Tmc2209DriverTest, ForwardsEveryRegisterWriteToTheCapability)
{
    RecordingTmcDriver capability;
    oat::adapters::Tmc2209Driver driver(capability);

    driver.begin();
    driver.beginSerial(19200);
    driver.microsteps(64);
    driver.rms_current(900);
    driver.rms_current(700, 0.5f);
    driver.toff(4);
    driver.blank_time(24);
    driver.vsense(true);
    driver.semin(0);
    driver.iholddelay(15);
    driver.TPOWERDOWN(255);
    driver.TCOOLTHRS(0xFFFFF);
    driver.SGTHRS(120);
    driver.en_spreadCycle(true);
    driver.pdn_disable(true);
    driver.mstep_reg_select(true);
    driver.I_scale_analog(false);
    driver.fclktrim(4);
    driver.VACTUAL(-500);
    driver.shaft(true);

    EXPECT_TRUE(capability.began);
    EXPECT_EQ(19200u, capability.serialBaudRate);
    EXPECT_EQ(64, capability.microstepsValue);
    EXPECT_EQ(700, capability.rmsCurrent);
    EXPECT_FLOAT_EQ(0.5f, capability.holdMultiplierValue);
    EXPECT_EQ(4, capability.toffValue);
    EXPECT_EQ(24, capability.blankTime);
    EXPECT_TRUE(capability.vsenseValue);
    EXPECT_EQ(0, capability.seminValue);
    EXPECT_EQ(15, capability.iholdDelay);
    EXPECT_EQ(255, capability.powerDown);
    EXPECT_EQ(0xFFFFFu, capability.coolThresholds);
    EXPECT_EQ(120, capability.stallGuardThreshold);
    EXPECT_TRUE(capability.spreadCycle);
    EXPECT_TRUE(capability.pdnDisabled);
    EXPECT_TRUE(capability.mstepRegisterSelect);
    EXPECT_FALSE(capability.scaleAnalog);
    EXPECT_EQ(4, capability.clockTrim);
    EXPECT_EQ(-500, capability.velocity);
    EXPECT_TRUE(capability.shaftValue);
}

TEST(Tmc2209DriverTest, ReportsTheCapabilitysSelfTestAndReadbacks)
{
    RecordingTmcDriver capability;
    capability.connectionAnswers  = false;
    capability.rmsCurrentReadback = 812;
    capability.csActual           = 17;
    capability.vsenseReadback     = true;
    oat::adapters::Tmc2209Driver driver(capability);

    EXPECT_FALSE(driver.testConnection());
    EXPECT_EQ(812, driver.rms_current());
    EXPECT_EQ(17, driver.cs_actual());
    EXPECT_TRUE(driver.vsense());

    capability.connectionAnswers = true;
    EXPECT_TRUE(driver.testConnection());
}

TEST(TinyGpsAdapterTest, PumpsTheReceiverAndReportsItsFix)
{
    StubGnssReceiver receiver;
    oat::adapters::TinyGpsAdapter adapter(receiver);

    EXPECT_TRUE(adapter.begin());
    EXPECT_FALSE(adapter.hasLocation());

    adapter.poll();
    adapter.poll();
    EXPECT_EQ(2u, receiver.polls);

    receiver.locationValid             = true;
    receiver.currentFix.locationValid  = true;
    receiver.currentFix.year           = 2026;
    receiver.currentFix.satellites     = 9;

    EXPECT_TRUE(adapter.hasLocation());
    const oat::types::GpsFix fix = adapter.fix();
    EXPECT_TRUE(fix.locationValid);
    EXPECT_EQ(2026, fix.year);
    EXPECT_EQ(9, fix.satellites);
}
