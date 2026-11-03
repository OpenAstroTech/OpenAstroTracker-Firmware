#include <gtest/gtest.h>

#include "core/FirmwareVersion.hpp"

TEST(FirmwareVersionTest, ParsesTheReleasePleaseFormat)
{
    EXPECT_EQ(11322, oat::core::firmwareVersionCode("v1.13.22"));
    EXPECT_EQ(11307, oat::core::firmwareVersionCode("v1.13.7"));
}

TEST(FirmwareVersionTest, AcceptsAVersionWithoutThePrefix)
{
    EXPECT_EQ(11322, oat::core::firmwareVersionCode("1.13.22"));
}

TEST(FirmwareVersionTest, EncodesEachComponentInItsOwnDigitField)
{
    EXPECT_EQ(20000, oat::core::firmwareVersionCode("v2.0.0"));
    EXPECT_EQ(10100, oat::core::firmwareVersionCode("v1.1.0"));
    EXPECT_EQ(10001, oat::core::firmwareVersionCode("v1.0.1"));
}

TEST(FirmwareVersionTest, MissingComponentsCountAsZero)
{
    EXPECT_EQ(11300, oat::core::firmwareVersionCode("v1.13"));
    EXPECT_EQ(10000, oat::core::firmwareVersionCode("v1"));
}

TEST(FirmwareVersionTest, StopsAtSuffixesAndGarbage)
{
    EXPECT_EQ(11322, oat::core::firmwareVersionCode("v1.13.22-beta"));
    EXPECT_EQ(0, oat::core::firmwareVersionCode(""));
    EXPECT_EQ(0, oat::core::firmwareVersionCode("v"));
    EXPECT_EQ(0, oat::core::firmwareVersionCode(nullptr));
}

TEST(FirmwareVersionTest, TheMigrationThresholdIsWhereTheCodeSays)
{
    // readPersistentData() resets the AZ/ALT home positions for anything older than 1.13.7.
    EXPECT_LT(oat::core::firmwareVersionCode("v1.13.6"), 11307);
    EXPECT_EQ(11307, oat::core::firmwareVersionCode("v1.13.7"));
    EXPECT_GT(oat::core::firmwareVersionCode("v1.14.0"), 11307);
}
