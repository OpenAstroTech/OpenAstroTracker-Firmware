#include <gtest/gtest.h>

#include "core/ActivityState.hpp"

namespace
{

oat::core::MountState stateWith(oat::core::StatusBit bit)
{
    oat::core::MountState state;
    state.reset(0);
    state.set(static_cast<uint16_t>(bit));
    return state;
}

}  // namespace

TEST(ActivityStateTest, IdleWhenAFlagIsSetButNothingMoves)
{
    // Zero is "parked" (the all-clear value), so idleness is a non-zero state with no axis
    // running and no activity flag that classifies it.
    oat::core::MountState state = stateWith(oat::core::StatusBit::Slewing);
    EXPECT_EQ(oat::core::ActivityState::Idle, oat::core::classifyActivity(state, false, false, false, false));
}

TEST(ActivityStateTest, ParkedWinsOverEverything)
{
    oat::core::MountState state;
    state.reset(0);  // parked is the all-clear value
    EXPECT_EQ(oat::core::ActivityState::Parked, oat::core::classifyActivity(state, true, true, true, true));
}

TEST(ActivityStateTest, ParkingBeatsHomingAndGuiding)
{
    const oat::core::MountState parking = stateWith(oat::core::StatusBit::Parking);
    EXPECT_EQ(oat::core::ActivityState::Parking, oat::core::classifyActivity(parking, true, true, true, true));

    const oat::core::MountState parkingPos = stateWith(oat::core::StatusBit::ParkingPos);
    EXPECT_EQ(oat::core::ActivityState::Parking, oat::core::classifyActivity(parkingPos, true, false, false, false));
}

TEST(ActivityStateTest, HomingBeatsGuiding)
{
    oat::core::MountState state = stateWith(oat::core::StatusBit::FindingHome);
    EXPECT_EQ(oat::core::ActivityState::Homing, oat::core::classifyActivity(state, true, true, false, false));
}

TEST(ActivityStateTest, GuidingIsReportedWhileAPulseRuns)
{
    const oat::core::MountState state = stateWith(oat::core::StatusBit::GuidePulse);
    EXPECT_EQ(oat::core::ActivityState::Guiding, oat::core::classifyActivity(state, false, true, false, false));
}

TEST(ActivityStateTest, SlewKindsAreDistinguished)
{
    const oat::core::MountState toTarget = stateWith(oat::core::StatusBit::SlewingToTarget);
    EXPECT_EQ(oat::core::ActivityState::SlewToTarget, oat::core::classifyActivity(toTarget, false, false, true, false));

    const oat::core::MountState freeSlew = stateWith(oat::core::StatusBit::SlewingFree);
    EXPECT_EQ(oat::core::ActivityState::FreeSlew, oat::core::classifyActivity(freeSlew, false, false, true, false));

    const oat::core::MountState manual = stateWith(oat::core::StatusBit::SlewingManual);
    EXPECT_EQ(oat::core::ActivityState::ManualSlew, oat::core::classifyActivity(manual, false, false, true, false));
}

TEST(ActivityStateTest, TrackingIsReportedWhenOnlyTheTrackingAxisMoves)
{
    const oat::core::MountState state = stateWith(oat::core::StatusBit::Tracking);
    EXPECT_EQ(oat::core::ActivityState::Tracking, oat::core::classifyActivity(state, false, false, false, true));
}

TEST(ActivityStateTest, AMovingAxisWithNoSlewBitsIsUnknown)
{
    // The legacy status string printed nothing in this window; the classification says so
    // explicitly instead of inventing "Idle". 0x0400 is not one of the activity bits.
    oat::core::MountState state;
    state.reset(0x0400);
    EXPECT_EQ(oat::core::ActivityState::Unknown, oat::core::classifyActivity(state, false, false, true, false));
}
