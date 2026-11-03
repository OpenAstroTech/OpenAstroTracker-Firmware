#pragma once

PUSH_NO_WARNINGS
#include <Arduino.h>
POP_NO_WARNINGS

#include "Configuration.hpp"
#include "ports/PortVocabulary.hpp"
#include "core/MountConfig.hpp"
#include "core/MountCoordinator.hpp"
#include "core/MountRuntimeSettings.hpp"
#include "core/SiteTime.hpp"
#include "types/DayTime.hpp"
#include "types/Declination.hpp"
#include "ports/IClock.hpp"
#include "ports/ILogger.hpp"
#include "ports/IMountReadModel.hpp"
#include "ports/IInfoDisplay.hpp"
#include "AxisBank.hpp"

namespace oat
{
namespace app
{
class HallSensorHoming;
class EndSwitch;

/// Everything the mount says about itself: the coordinate readouts, the status strings and the
/// motion predicates.
///
/// This is the *formatting* half of `ports::IMountReadModel`, not the whole port. The port is
/// cross-cutting — `checkRALimit` belongs to the homing cluster, `calculateStepperPositions` to
/// the axes cluster — so a class implementing all of it would have to reach every other class.
/// What does move cleanly is the half that only *reads*: it takes references to the state it
/// reports on and never mutates any of it, which is why it could be lifted out of the executor
/// without re-sequencing anything.
///
/// Two members are scratch, and they are here because the strings this class returns point into
/// them: `scratchBuffer` backs the two `*Text` port methods, and
/// `_readoutScratch`/`_infoStatusScratch` back the status strings. The rule the ports state —
/// "valid until the next call to the same method" — is unchanged by the move.
class MountReadout final : public oat::ports::IMountReadModel, public oat::ports::IInfoDisplaySource
{
  public:
    /// `checkRALimit()` is the one read this class cannot make for itself: reaching the limit *stops
    /// the tracker*, so the decision belongs to the motion executor and the answer is asked for
    /// through this callback. A function pointer and a context rather than a virtual, for the same
    /// reason `SiteTimeService::LatitudeObserver` is one: a vtable costs SRAM on AVR.
    struct RaLimitQuery {
        void *context;
        float (*hoursToLimit)(void *context);

        bool valid() const
        {
            return hoursToLimit != nullptr;
        }
    };

    /// The mount's coordinate state is shared with the executor, which owns it and mutates it
    /// when it moves an axis or writes a target. Everything is held by reference for that reason:
    /// this class reports, it does not own. The two coordinates are mutable references because
    /// `targetRA()`/`targetDEC()` hand the caller a writable target, as they always have.
    MountReadout(AxisBank &axes,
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
                 RaLimitQuery raLimit);

    oat::types::DayTime currentRA() const;
    oat::types::Declination currentDEC() const;

    const char *raText(uint8_t type, uint8_t active = 0);
    const char *decText(uint8_t type, uint8_t active = 0);

    /// The motion predicates. Every one of them is a question about `core::MountState` plus the
    /// axes, so they belong with the rest of the reads.
    byte slewStatus() const;
    bool isAxisRunning(oat::ports::StepperAxis axis);
    bool isSlewingTRK() const;
    bool isGuiding() const;
    bool isFindingHome() const;

    bool getStepperProgress(int &raPercentage, int &decPercentage);
    oat::ports::InfoDisplayActivity activity() override;

    float getStepsPerDegree(oat::ports::StepperAxis which);
    bool isRunningAZ() const;
    bool isRunningALT() const;
    long getCurrentStepperPosition(oat::ports::StepperAxis which);
    long getCurrentStepperPosition(int direction);
    oat::types::DayTime calculateLst();
    oat::types::DayTime calculateHa();

    /// The targets are the executor's storage, handed out writable because `:Sr#`/`:Sd#` write them
    /// in place — the port has always exposed them that way.
    oat::types::DayTime &targetRA();
    oat::types::Declination &targetDEC();
    oat::types::DayTime hourAngle();

    void calculateStepperPositions(float raCoord, float decCoord, long &raPos, long &decPos);
    void calculateRAandDECSteppers(long &targetRASteps, long &targetDECSteps, long pSolutions[6] = nullptr) const;

    bool isSlewingIdle() const;
    bool isParking() const;
    float plannedRaSteps() const;
    float plannedDecSteps() const;
    bool isBootComplete();
    bool isNorthernHemisphere() const override;

    /// The port asks this, and the answer comes from the executor through `_raLimit`: reaching the
    /// limit stops the tracker, so the decision is not this class's to make.
    float checkRALimit() override;

    /// The command counter lives in the executor (the command layer is its only writer), so this
    /// reads and bumps it through a reference.
    void commandReceived() override;

    float getTrackedHours() const;
    const oat::types::DayTime HA() const;

    /// `ports::IInfoDisplaySource`: the one frame the status panel draws.
    void fillInfoDisplayState(oat::ports::InfoDisplayState &state) override;

    /// The status strings. The `String` ones are internal to the class; the `const char *` ones are
    /// the ports, and their storage rule is the one the port documents.
    String getStatusStateString();
    const char *getStatusString();
    const char *getStepperInfo();
    const char *getMountHardwareInfo();
    const char *getAutoHomingStates() const;
    long getNumCommandsReceived() override;

    /// The status line the panel shows, pointing into this class's buffer so it survives the call.
    const char *panelStatusText();

  private:
    String homingStateText(bool present, const HallSensorHoming *sensor) const;

    AxisBank &_axes;
    oat::core::MountCoordinator &_coordinator;
    oat::core::MountRuntimeSettings &_settings;
    const oat::core::MountConfig &_config;
    oat::core::SiteTime &_siteTime;
    oat::types::DayTime &_targetRa;
    oat::types::Declination &_targetDec;
    float &_zeroPosDec;
    oat::ports::IClock &_clock;
    oat::ports::ILogger &_logger;
    long &_commandsReceived;
    bool &_bootComplete;
    RaLimitQuery _raLimit;

    mutable String _readoutScratch;
    String _infoStatusScratch;
    char scratchBuffer[24];
};

}  // namespace app
}  // namespace oat
