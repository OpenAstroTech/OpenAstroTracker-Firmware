#include <gtest/gtest.h>

#include "core/SiteTime.hpp"
#include "core/SiderealClock.hpp"

namespace
{
constexpr unsigned long kOneSecond = 1000;
constexpr unsigned long kOneDay    = 86400UL * 1000UL;
}  // namespace

TEST(SiteTimeTest, LocalTimeAdvancesWithTheClock)
{
    oat::core::SiteTime site;
    site.setLocalStartTime(oat::types::DayTime(20, 30, 0), 5000);

    EXPECT_NEAR(20.5f, site.localTimeAt(5000).getTotalHours(), 0.001f);
    EXPECT_NEAR(20.5f + 90.0f / 3600.0f, site.localTimeAt(5000 + 90 * kOneSecond).getTotalHours(), 0.001f);
}

TEST(SiteTimeTest, UtcTimeSubtractsTheOffset)
{
    oat::core::SiteTime site;
    site.setLocalStartTime(oat::types::DayTime(20, 0, 0), 0);
    site.setLocalUtcOffset(2);

    EXPECT_NEAR(18.0f, site.utcTimeAt(0).getTotalHours(), 0.001f);
}

TEST(SiteTimeTest, UtcTimeHandlesANegativeOffset)
{
    oat::core::SiteTime site;
    site.setLocalStartTime(oat::types::DayTime(20, 0, 0), 0);
    site.setLocalUtcOffset(-5);

    EXPECT_NEAR(1.0f, site.utcTimeAt(0).getTotalHours(), 0.001f);
}

TEST(SiteTimeTest, DateDoesNotRollBeforeLocalMidnight)
{
    oat::core::SiteTime site;
    site.setLocalStartDate({2024, 3, 10});
    site.setLocalStartTime(oat::types::DayTime(22, 0, 0), 0);

    const oat::core::CalendarDate date = site.localDateAt(30 * 60 * kOneSecond);  // 22:30 local

    EXPECT_EQ(2024, date.year);
    EXPECT_EQ(3, date.month);
    EXPECT_EQ(10, date.day);
}

TEST(SiteTimeTest, DateRollsAtLocalMidnight)
{
    oat::core::SiteTime site;
    site.setLocalStartDate({2024, 3, 10});
    site.setLocalStartTime(oat::types::DayTime(22, 0, 0), 0);

    const oat::core::CalendarDate date = site.localDateAt(3 * 3600 * kOneSecond);  // 01:00 local

    EXPECT_EQ(2024, date.year);
    EXPECT_EQ(3, date.month);
    EXPECT_EQ(11, date.day);
}

TEST(SiteTimeTest, DateRollsAcrossAMonthBoundary)
{
    oat::core::SiteTime site;
    site.setLocalStartDate({2024, 2, 28});
    site.setLocalStartTime(oat::types::DayTime(12, 0, 0), 0);

    const oat::core::CalendarDate date = site.localDateAt(kOneDay);  // noon the next day

    EXPECT_EQ(2024, date.year);
    EXPECT_EQ(2, date.month);
    EXPECT_EQ(29, date.day);  // 2024 is a leap year
}

TEST(SiteTimeTest, LstMatchesTheSiderealFormulaForTheUtcInstant)
{
    // J2000.0: 2000-01-01 12:00 UTC at Greenwich gives a sidereal time of about 18h 41m 50s.
    oat::core::SiteTime site;
    site.setLongitude(oat::types::Longitude(0.0f));
    site.setLocalUtcOffset(0);
    site.setLocalStartDate({2000, 1, 1});
    site.setLocalStartTime(oat::types::DayTime(12, 0, 0), 0);

    const float lst = site.lstAt(0).getTotalHours();

    EXPECT_NEAR(18.6974f, lst, 0.01f) << "LST was " << lst;
}

TEST(SiteTimeTest, LstUsesTheUtcDateNotTheLocalOne)
{
    // 01:00 local at UTC+2 is 23:00 UTC on the *previous* day; using the local date here would
    // shift the answer by nearly 24 sidereal hours.
    oat::core::SiteTime site;
    site.setLongitude(oat::types::Longitude(13.0f));
    site.setLocalUtcOffset(2);
    site.setLocalStartDate({2024, 6, 15});
    site.setLocalStartTime(oat::types::DayTime(1, 0, 0), 0);

    const float lst = site.lstAt(0).getTotalHours();

    const float expected = oat::core::SiderealClock::localSiderealTime(13.0, 2024, 6, 14, 23.0f).getTotalHours();
    EXPECT_NEAR(expected, lst, 0.001f);
}

TEST(SiteTimeTest, LstAdvancesAtTheSiderealRate)
{
    // One solar hour advances sidereal time by 1.0027 hours, because the sidereal day is shorter.
    oat::core::SiteTime site;
    site.setLongitude(oat::types::Longitude(-70.0f));
    site.setLocalUtcOffset(-5);
    site.setLocalStartDate({2024, 2, 1});
    site.setLocalStartTime(oat::types::DayTime(20, 0, 0), 0);

    const float start  = site.lstAt(0).getTotalHours();
    const float anHour = site.lstAt(3600UL * 1000UL).getTotalHours();

    float delta = anHour - start;
    if (delta < -12.0f)
    {
        delta += 24.0f;
    }

    EXPECT_NEAR(1.0027f, delta, 0.01f);
}

TEST(SiteTimeTest, SettingTheSiderealTimeAlsoSetsTheRaZeroPoint)
{
    // Home RA is wherever the sky was when the session started; that has always been the rule.
    oat::core::SiteTime site;
    site.setLst(oat::types::DayTime(7, 30, 0));

    EXPECT_NEAR(7.5f, site.lst().getTotalHours(), 0.001f);
    EXPECT_NEAR(7.5f, site.raZeroPoint().getTotalHours(), 0.001f);
}

TEST(SiteTimeTest, ASyncMovesTheZeroPointButNotTheClock)
{
    oat::core::SiteTime site;
    site.setLst(oat::types::DayTime(7, 30, 0));

    site.adjustRaZeroPoint(1.25f);

    EXPECT_NEAR(7.5f, site.lst().getTotalHours(), 0.001f) << "the sidereal clock must not move";
    EXPECT_NEAR(8.75f, site.raZeroPoint().getTotalHours(), 0.001f);
}

TEST(SiteTimeTest, AdjustingTheZeroPointWrapsThroughMidnight)
{
    oat::core::SiteTime site;
    site.setLst(oat::types::DayTime(23, 0, 0));

    site.adjustRaZeroPoint(3.0f);

    EXPECT_NEAR(2.0f, site.raZeroPoint().getTotalHours(), 0.001f);
}

TEST(SiteTimeTest, ReSettingTheSiderealTimeDiscardsTheSyncOffset)
{
    // Setting LST resets the zero point, which is what a new session does.
    oat::core::SiteTime site;
    site.setLst(oat::types::DayTime(7, 0, 0));
    site.adjustRaZeroPoint(2.0f);

    site.setLst(oat::types::DayTime(9, 0, 0));

    EXPECT_NEAR(9.0f, site.raZeroPoint().getTotalHours(), 0.001f);
}
