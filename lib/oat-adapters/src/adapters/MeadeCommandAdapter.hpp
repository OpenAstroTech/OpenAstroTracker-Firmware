#pragma once

#include "types/MountEvent.hpp"
#include "ports/IEventSink.hpp"
#include "adapters/meade/MeadeParser.hpp"
#include "adapters/meade/PendingReplies.hpp"
#include "ports/IClock.hpp"
#include "ports/IMountConfiguration.hpp"
#include "hal/WarningGuard.hpp"

PUSH_NO_WARNINGS
#include <WString.h>  // `String`: the command handler takes one from the transport
POP_NO_WARNINGS

#include "ports/IDisplay.hpp"
#include "ports/ILogRetention.hpp"
#include "ports/IGps.hpp"
#include "ports/IGyro.hpp"
#include "ports/IMountEvents.hpp"
#include "ports/IMountMotion.hpp"
#include "ports/IMountOptionalAxes.hpp"
#include "ports/IMountReadModel.hpp"
#include "ports/IMountSiteTime.hpp"
#include "ports/ITransport.hpp"

// Forward declarations

/// Everything the command layer needs from the mount, and nothing else.
///
/// The adapter used to hold a `Mount *` and call 122 methods on it, which made the god object the
/// command layer's real interface: there was no way to drive a command from a test, and no place
/// that said which parts of the mount a host can actually reach. The ports below are that list.
/// `IMountConfiguration` extends `IMountMotion`, so the motion entry points come with it.
struct MeadeCommandPorts {
    oat::ports::IMountConfiguration *configuration = nullptr;
    oat::ports::IMountOptionalAxes *axes           = nullptr;
    oat::ports::IMountReadModel *readModel         = nullptr;
    oat::ports::IMountSiteTime *siteTime           = nullptr;
    oat::ports::IMountEvents *events               = nullptr;
    /// The same clock the mount uses; the deferred-reply table measures deadlines on it.
    oat::ports::IClock *clock = nullptr;
    /// The levelling sensor, or the null object on a board without one.
    oat::ports::IGyro *gyro = nullptr;
    /// The GPS receiver, or null on a board without one; `:gT#` answers "not yet" without it.
    oat::ports::IGps *gps = nullptr;
    /// The retained debug log, or null when nothing is retained; `:D#` says so then.
    oat::ports::ILogRetention *logRetention = nullptr;
    /// Called when the command layer takes the display for a serial host or gives it back. The
    /// composition root points it at the session flag the menu reads; null on a board without
    /// serial control. A callback rather than a port because it carries one bit, and a vtable
    /// would cost AVR SRAM in an object that is a single global.
    void (*serialControlChanged)(bool active, void *context) = nullptr;
    void *serialControlContext                               = nullptr;
};

class MeadeCommandAdapter : private oat::adapters::meade::IMeadeHandlers, public oat::ports::IEventSink
{
  public:
    static MeadeCommandAdapter *createProcessor(const MeadeCommandPorts &ports, oat::ports::IDisplay *display);
    static MeadeCommandAdapter *instance();

    /// Runs one command and returns the bytes to send, or "" when there is nothing to send now.
    /// `origin` is the transport the command arrived on: a handler that defers its reply sends
    /// the answer there when the work finishes, so a reply started on Wi-Fi can never be written
    /// to the serial port that issued the next command. A caller that passes no transport (an
    /// internal command like the `:Qq#` the menu sends) gets no deferral.
    const char *processCommand(String inCmd, oat::ports::ITransport *origin = nullptr);

    /// Sends every reply whose work finished or whose deadline passed. Called once per main-loop
    /// iteration; the event-driven half of this runs from `onMountEvent()`.
    void tick();

    /// Forgets the replies owed to a transport that has gone away. Their answers are not wrong,
    /// they are undeliverable.
    void transportGone(oat::ports::ITransport *transport);

    /// The number of replies still owed. Diagnostics and tests.
    uint8_t pendingReplies() const;

    /// `ports::IEventSink`: the deferred replies complete here.
    void onMountEvent(const oat::types::MountEvent &event) override;

    ~MeadeCommandAdapter() override;

  private:
    MeadeCommandAdapter(const MeadeCommandPorts &ports, oat::ports::IDisplay *display);

    /// Hands the reply to the table instead of writing it inline. The handler's own return value
    /// is then ignored, and `processCommand()` reports "no bytes yet" rather than an empty answer.
    /// A full table declines the deferral, so the handler's inline answer goes out instead: a host
    /// waiting on a reply that will never come is worse than an immediate, conventional answer.
    void deferReply(oat::adapters::meade::ReplyKind kind, oat::types::MountEventType completesOn, uint32_t timeoutMs);

    /// Formats and writes one deferred reply.
    void sendPendingReply(const oat::adapters::meade::PendingReply &reply, bool succeeded);

    // Persist a freshly-built response across the handler return.
    // The returned pointer is valid until the next call to `store`.
    const char *store(oat::adapters::meade::MeadeResponse &response);

    // IMeadeGetHandlers overrides. Each method returns a typed domain value;
    // the parser layer handles all Meade wire formatting.
    const char *onFirmwareVersion() override;
    const char *onProductName() override;
    oat::adapters::meade::RaCoordinate onCurrentRa() override;
    oat::adapters::meade::RaCoordinate onTargetRa() override;
    oat::adapters::meade::DecCoordinate onCurrentDec() override;
    oat::adapters::meade::DecCoordinate onTargetDec() override;
    const char *onMountStatus() override;
    bool onIsSlewing() override;
    bool onIsTracking() override;
    bool onIsGuiding() override;
    oat::adapters::meade::MeadeLatitude onSiteLatitude() override;
    oat::adapters::meade::MeadeLongitude onSiteLongitude() override;
    int onUtcOffset() override;
    oat::adapters::meade::MeadeLocalTime onLocalTime() override;
    oat::adapters::meade::MeadeLocalDate onLocalDate() override;
    oat::adapters::meade::MeadeClockFormat onClockFormat() override;
    oat::adapters::meade::MeadeTrackingRate onTrackingRate() override;
    const char *onSiteName(uint8_t index) override;

    // IMeadeSetHandlers overrides. Each method receives a parser-validated
    // typed value and returns whether the mount accepted it.
    bool onSetTargetDec(oat::adapters::meade::DecCoordinate dec) override;
    bool onSetTargetRa(oat::adapters::meade::RaCoordinate ra) override;
    bool onSetLocalSiderealTime(oat::adapters::meade::MeadeLocalTime lst) override;
    bool onSetHomePoint() override;
    bool onSetHourAngle(uint8_t hours, uint8_t minutes) override;
    bool onSyncCoordinates(oat::adapters::meade::DecCoordinate dec, oat::adapters::meade::RaCoordinate ra) override;
    bool onSetSiteLatitude(oat::adapters::meade::MeadeLatitude lat) override;
    bool onSetSiteLongitude(oat::adapters::meade::MeadeLongitude lon) override;
    bool onSetUtcOffset(int hours) override;
    bool onSetLocalTime(oat::adapters::meade::MeadeLocalTime t) override;
    bool onSetLocalDate(oat::adapters::meade::MeadeLocalDate d) override;

    // IMeadeQuitHandlers overrides. All callbacks are side-effect only; the
    // dispatcher emits an empty wire response regardless.
    void onStopAll() override;
    void onStopDirectionalAll() override;
    void onStopEast() override;
    void onStopWest() override;
    void onStopNorth() override;
    void onStopSouth() override;
    void onQuitControlMode() override;

    // IMeadeDistanceHandlers overrides.
    bool onIsSlewingRaOrDec() override;

    // IMeadeInitHandlers overrides.
    void onEnterSerialControl() override;

    // IMeadeSyncControlHandlers overrides.
    void onSyncToTarget() override;

    // IMeadeHomeHandlers overrides.
    void onPark() override;
    void onSlewToHome() override;
    void onUnpark() override;
    void onSetAzAltHome() override;

    // IMeadeSlewRateHandlers overrides.
    void onSetSlewRate(uint8_t rate) override;

    // IMeadeGpsHandlers overrides.
    bool onStartGpsAcquisition(const char *timeoutPayload) override;

    // IMeadeFocusHandlers overrides.
    void onFocusContinuousIn() override;
    void onFocusContinuousOut() override;
    void onFocusMoveBy(long steps) override;
    void onFocusSetSpeedByRate(int rate) override;
    void onFocusStop() override;
    long onFocusGetPosition() override;
    bool onFocusIsAvailable() override;
    void onFocusSetPosition(long steps) override;
    bool onFocusGetState() override;

    // IMeadeMovementHandlers overrides.
    void onStartSlewToTarget() override;
    void onTrackingOn() override;
    void onTrackingOff() override;
    void onGuidePulse(oat::adapters::meade::MoveDirection dir, int durationMs) override;
    void onMoveAzAltHome() override;
    void onMoveAzimuth(float arcMinutes) override;
    void onMoveAltitude(float arcMinutes) override;
    void onSlewEast() override;
    void onSlewWest() override;
    void onSlewNorth() override;
    void onSlewSouth() override;
    void onMoveStepper(oat::adapters::meade::MovementAxis axis, long steps) override;
    bool onHomeRa(int direction, const char *distancePayload) override;
    bool onHomeDec(int direction, const char *distancePayload) override;

    // IMeadeExtraHandlers overrides.
    void onFactoryReset() override;
    void onDriftAlignment(int duration) override;
    float onGetRaStepsPerDegree() override;
    float onGetDecStepsPerDegree() override;
    float onGetAltStepsPerDegree() override;
    float onGetAzStepsPerDegree() override;
    oat::adapters::meade::ExtraDecLimits onGetDecLimits() override;
    float onGetTrackingSpeedCalibration() override;
    float onGetRemainingSafeTime() override;
    float onGetTrackingSpeed() override;
    int onGetBacklashSteps() override;
    const char *onGetAutoHomingStates() override;
    oat::adapters::meade::ExtraAzAltPositions onGetAzAltPositions() override;
    oat::adapters::meade::ExtraStepperCoords onGetTargetCoordinatePositions(float raCoord, float decCoord) override;
    const char *onGetStepperInfo() override;
    const char *onGetMountHardwareInfo() override;
    const char *onGetLogBuffer() override;
    long onGetRaHomingOffset() override;
    long onGetDecHomingOffset() override;
    bool onGetHemisphere() override;
    oat::adapters::meade::ExtraHms onGetHourAngle() override;
    oat::adapters::meade::ExtraHms onGetLocalSiderealTime() override;
    const char *onGetNetworkStatus() override;
    void onSetRaStepsPerDegree(float v) override;
    void onSetDecStepsPerDegree(float v) override;
    void onSetAzStepsPerDegree(float v) override;
    void onSetAltStepsPerDegree(float v) override;
    void onSetDecLimitLower(bool havePayload, float value) override;
    void onSetDecLimitUpper(bool havePayload, float value) override;
    void onClearDecLimitLower() override;
    void onClearDecLimitUpper() override;
    void onSetTrackingSpeedCalibration(float v) override;
    void onSetTrackingStepperPosition(long v) override;
    void onSetManualSlewMode(bool enable) override;
    void onSetRaManualSpeed(float v) override;
    void onSetDecManualSpeed(float v) override;
    void onSetBacklashCorrection(int v) override;
    void onSetRaHomingOffset(long v) override;
    void onSetDecHomingOffset(long v) override;
    bool onLevelIsAvailable() override;
    oat::adapters::meade::ExtraPitchRoll onLevelGetReferenceAngles() override;
    oat::adapters::meade::ExtraPitchRoll onLevelGetCurrentAngles() override;
    float onLevelGetTemperature() override;
    void onLevelSetReferencePitch(float v) override;
    void onLevelSetReferenceRoll(float v) override;
    void onLevelStartup() override;
    void onLevelShutdown() override;

    // The mount, as four ports instead of one pointer (PLAN.md Phase 5 step 3). No `Mount *`
    // member: every call site below goes through one of these, which is what makes the command
    // layer's dependency on the mount visible in one place.
    oat::ports::IMountConfiguration *_config                       = nullptr;
    oat::ports::IMountMotion *_motion                              = nullptr;
    oat::ports::IMountOptionalAxes *_axes                          = nullptr;
    oat::ports::IMountReadModel *_read                             = nullptr;
    oat::ports::IMountSiteTime *_siteTime                          = nullptr;
    oat::ports::IMountEvents *_events                              = nullptr;
    oat::ports::IClock *_clock                                     = nullptr;
    oat::ports::IGyro *_gyro                                       = nullptr;
    oat::ports::IGps *_gps                                         = nullptr;
    oat::ports::ILogRetention *_logRetention                       = nullptr;
    void (*_serialControlChanged)(bool active, void *context) = nullptr;
    void *_serialControlContext                               = nullptr;

    /// Tells the composition root that a host took the display or left it. `:Qq#` and the enter
    /// command are the only callers.
    void setSerialControl(bool active);

    /// Pumps the receiver and, on a fresh fix, sets the site and the clock from it. Shared by
    /// `:gT#` and nothing else: the HA screen does the same through its own port.
    bool acquireGpsFix();
    // The transport the current command arrived on; null for commands the firmware issues itself.
    oat::ports::ITransport *_origin = nullptr;
    bool _deferredThisCommand  = false;
    oat::adapters::meade::PendingReplies<> _pending;
    oat::ports::IDisplay *_display;
    static MeadeCommandAdapter *_instance;
    oat::adapters::meade::MeadeResponse _response;

    // Storage backing the pointer-returning Get callbacks (firmware/product
    // names use string literals; mount status / site name use these buffers).
    String _mountStatusScratch;
    char _siteNameScratch[8];
};
