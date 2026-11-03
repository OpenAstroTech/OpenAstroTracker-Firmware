#pragma once

#include "Configuration.hpp"
#include "adapters/ConsoleLog.hpp"
#include "adapters/InfoDisplayLayout.hpp"
#include "hal/WarningGuard.hpp"
#include "ports/IClock.hpp"
#include "ports/IInfoDisplay.hpp"

PUSH_NO_WARNINGS
#include <WString.h>  // `String`: the boot console takes and hands back one
POP_NO_WARNINGS

namespace oat
{
namespace hal
{
class IOledPanel;
}
}  // namespace oat

namespace oat
{
namespace adapters
{

/// `ports::IInfoDisplay` for the 128x64 status panel.
///
/// The panel used to be a renderer subclass that the mount owned; it is now an adapter the
/// composition root builds, drawing through `hal::IOledPanel` from a `ports::InfoDisplayState` POD
/// it is handed — neither the mount nor the renderer reads the other.
///
/// The boot console is part of this panel: the firmware prints its bring-up lines here, so the
/// adapter keeps the 16-line ring and the six-line window.
class Ssd1306InfoDisplay final : public oat::ports::IInfoDisplay
{
  public:
    static constexpr int kMaxConsoleLines     = oat::adapters::ConsoleLog::kCapacity;
    static constexpr int kConsoleVisibleLines = oat::adapters::ConsoleLog::kVisible;

    Ssd1306InfoDisplay(oat::hal::IOledPanel &panel, oat::ports::IClock &clock);

    bool begin() override;

    void render(const oat::ports::InfoDisplayState &state) override;

    /// Switches between the boot console and the mount status frame.
    void setConsoleMode(bool active);

    /// Appends a console line and repaints. Returns the line index, clamped to the ring.
    int addConsoleText(const String &text);

    /// Rewrites one console line in place and repaints.
    void updateConsoleText(int line, const String &text);

  private:
    void renderConsole();
    void drawHeader();
    void drawConsole();
    void drawIndicators(const oat::ports::InfoDisplayState &state);
    void drawTime(const char *label, const oat::types::DayTime &time);
    void drawProgressBar(int percRA, int percDEC);
    void drawStepperState(const char *name, bool active, int xoff, int width, int textOffX = 0);
    void drawStepperStates(const oat::ports::InfoDisplayState &state);
    void drawCommunicationStatus(const oat::ports::InfoDisplayState &state);
    void drawCoordinate(int x, int y, const char *coord);
    void drawCoordinates(const oat::ports::InfoDisplayState &state);
    void drawMountPosition(const oat::ports::InfoDisplayState &state);
    void drawStatus(const oat::ports::InfoDisplayState &state);
    int xRAPixel(float ra) const;
    int yDECPixel(float dec) const;

    /// The panel's own scale geometry. The DEC span is the one thing that differs per product:
    /// the mount and explorer firmware map the whole circle, the tracker half of it.
    oat::adapters::InfoDisplayScale scale() const;

    oat::hal::IOledPanel &_panel;
    oat::ports::IClock &_clock;
    oat::adapters::ConsoleLog _console;
    bool _consoleMode;
    char _commLetter;
    long _lastNumCmds;

    static constexpr int kStatusBounceHeight = 63 - 11;
};

}  // namespace adapters
}  // namespace oat
