#include "MenuHost.hpp"

#include "MenuSurface.hpp"
#include "ui/MenuIds.hpp"
#include "UiScreens.hpp"
#include "BoardWiring.hpp"

#include "ui/screens/DecMenu.hpp"
#include "ui/screens/FocusMenu.hpp"
#include "ui/screens/HomeMenu.hpp"
#include "ui/SlewStatusView.hpp"
#include "ui/screens/InfoMenu.hpp"
#include "ui/screens/PoiMenu.hpp"
#include "ui/screens/RaMenu.hpp"

#include "adapters/MeadeCommandAdapter.hpp"
#include "SerialPump.hpp"

namespace oat
{
namespace app
{
namespace
{
#if DISPLAY_TYPE > 0
    #if LCD_BUTTON_TEST == 1
oat::types::Button lastKey = oat::types::Button::None;
    #endif

oat::types::Button lcd_key;
unsigned long lastTrackingStatusPrint = 0;

/// The converted screens own their own selection and field cursor.
oat::app::HomeMenu homeMenu;
oat::app::RaMenu raMenu;
oat::app::DecMenu decMenu;

    #if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
oat::app::FocusMenu focusMenu;
    #endif

/// True while the guided startup waits for the hour angle, which is the only state in which the HA
/// screen reports back to it.
bool startupAwaitingHa()
{
    if (!kHasGuidedStartup)
    {
        return false;
    }
    return oat::app::startupWizard.step() == oat::app::StartupWizard::Step::WaitForHaCompletion;
}

/// True while the guided startup waits for the level (roll) step, which is the only time the
/// calibration screen answers to the wizard.
bool startupAwaitingRoll()
{
    if (!kHasGuidedStartup)
    {
        return false;
    }
    return oat::app::startupWizard.step() == oat::app::StartupWizard::Step::WaitForRollCompletion;
}

/// True while the guided startup waits for the pole alignment, which changes what SELECT means in
/// the control menu.
bool startupAwaitingPole()
{
    if (!kHasGuidedStartup)
    {
        return false;
    }
    return oat::app::startupWizard.step() == oat::app::StartupWizard::Step::WaitForPoleCompletion;
}

/// Applies what the startup wizard asked for. The wizard knows the sequence; the menu, the flags and
/// the tracking toggle are the loop's, so it says what it wants and this does it.
void applyStartupOutcome(const oat::app::StartupOutcome &outcome)
{
    switch (outcome.action)
    {
        case oat::app::StartupAction::HandOverToControlMenu:
            loopState.inStartup      = false;
            loopState.okToUpdateMenu = false;
            if (outcome.caption != nullptr && menuDisplayPort != nullptr)
            {
                menuDisplayPort->writeLine(0, outcome.caption);
            }
            menu.setActive(Control_Menu);
            oat::app::controlMenu.startManual();
            break;

        case oat::app::StartupAction::HandOverToCalibration:
            loopState.inStartup = false;
            if (outcome.caption != nullptr && menuDisplayPort != nullptr)
            {
                menuDisplayPort->writeLine(0, outcome.caption);
            }
            menu.setActive(Calibration_Menu);
            break;

        case oat::app::StartupAction::HandOverToHaMenu:
            loopState.inStartup = false;
            if (outcome.caption != nullptr && menuDisplayPort != nullptr)
            {
                menuDisplayPort->writeLine(0, outcome.caption);
            }
            menu.setActive(HA_Menu);
            break;

        case oat::app::StartupAction::Completed:
            loopState.inStartup      = false;
            loopState.okToUpdateMenu = true;
            if (kTrackOnBoot)
            {
                ui.motion->startSlewing(TRACKING);
            }
            menu.setActive(RA_Menu);
            menu.updateDisplay();
            break;

        case oat::app::StartupAction::None:
        default:
            break;
    }
}

/// What the loop hands a converted screen: the key that just settled and the key held now.
oat::app::MenuKeyInput screenInput()
{
    oat::types::Button edgeKey    = oat::types::Button::None;
    const bool changed       = (menuButtons != nullptr) && menuButtons->keyChanged(&edgeKey);
    const oat::types::Button held = (menuButtons != nullptr) ? menuButtons->pressed() : oat::types::Button::None;
    return oat::app::MenuKeyInput {changed ? edgeKey : oat::types::Button::None, held};
}

}  // namespace
}  // namespace app
}  // namespace oat

namespace oat
{
namespace app
{
void menuLoop()
{
    #if LCD_BUTTON_TEST == 1
    int adc_key_in;

    menu.setCursor(0, 0);
    menu.printMenu("Key Diagnostic");
    lcd_key       = (menuButtons != nullptr) ? menuButtons->pressed() : oat::types::Button::None;
    const int key = static_cast<int>(lcd_key);
    bool changed  = (menuButtons != nullptr) && menuButtons->keyChanged(&lastKey);

    adc_key_in = (menuButtons != nullptr) ? static_cast<int>(menuButtons->rawValue()) : 0;

    menu.setCursor(0, 1);
    char buf[128];
    sprintf(buf, "A:%4d %d ", adc_key_in, key);
    String state = String(buf);
    switch (lcd_key)
    {
        case oat::types::Button::None:
            state += "None";
            break;
        case oat::types::Button::Select:
            state += "Select";
            break;
        case oat::types::Button::Left:
            state += "Left";
            break;
        case oat::types::Button::Right:
            state += "Right";
            break;
        case oat::types::Button::Up:
            state += "Up";
            break;
        case oat::types::Button::Down:
            state += "Down";
            break;
        default:
            state += "Invalid";
            break;
    }

    menu.printMenu(state);
    if (changed)
    {
        Serial.println(static_cast<int>(lastKey));
    }

    return;

    #endif

    // Give the mount a time slice to do its thing...
    ui.tick();
    serviceInfoDisplay();

    // The slew progress view owns the screen only while an axis is moving; the rest of the time
    // the menu draws it. This used to be a call from inside `Mount::loop()`.
    if ((ui.read->isAxisRunning(oat::ports::RA_STEPS) || ui.read->isAxisRunning(oat::ports::DEC_STEPS)) && (menuDisplayPort != nullptr))
    {
        oat::app::slewStatusView.renderThrottled(*ui.read, oat::app::serialHostOwnsDisplay(), ui.clock->now(), *menuDisplayPort);
    }

    // Update the LCD display
    unsigned long now = millis();
    if (!uiSession.serialControl && loopState.okToUpdateMenu && !loopState.inStartup && !ui.motion->isSlewingRAorDEC())
    {
        // Main menu display
        menu.updateDisplay();
    }

    // Tracking marker
    if ((ui.read->isBootComplete()) && (now - lastTrackingStatusPrint > 200))
    {
        menu.printAt(15, 0, ui.motion->isSlewingTRK() ? '&' : '`');
        lastTrackingStatusPrint = now;
    }

    menu.setCursor(0, 1);

    #if defined(ARDUINO_ARCH_RP2040)
    // On RP2040, the Philhower core does not reliably call serialEvent() for the
    // USB CDC Serial port when a host application opens the port and immediately
    // sends data (e.g. OATControl). Poll explicitly on every loop() iteration so
    // that commands are always processed regardless of the serial-control state.
    processSerialData();
    #endif
    if (uiSession.serialControl)
    {
        oat::types::Button serialKey = oat::types::Button::None;
        if ((menuButtons != nullptr) && menuButtons->keyChanged(&serialKey))
        {
            lcd_key = serialKey;
            if (lcd_key == oat::types::Button::Select)
            {
                loopState.quitSerialOnNextButtonRelease = true;
            }
            else if ((lcd_key == oat::types::Button::None) && loopState.quitSerialOnNextButtonRelease)
            {
                MeadeCommandAdapter::instance()->processCommand(":Qq#");
                loopState.quitSerialOnNextButtonRelease = false;
            }
        }
        serialLoop();
    }
    else
    {
        bool waitForButtonRelease = false;

        // Handle the keys
        if (kHasGuidedStartup && loopState.inStartup)
        {
            const oat::app::StartupOutcome outcome = oat::app::startupWizard.handleKey(screenInput(), ui);
            applyStartupOutcome(outcome);
            if (outcome.result == oat::app::MenuKeyResult::WaitForRelease)
            {
                waitForButtonRelease = true;
            }
        }
        else
        {
            switch (menu.getActive())
            {
                case RA_Menu:
                    {
                        const oat::app::MenuKeyResult result = raMenu.handleKey(screenInput(), ui);
                        if (result == oat::app::MenuKeyResult::NextScreen)
                        {
                            menu.setNextActive();
                        }
                        else if (result == oat::app::MenuKeyResult::WaitForRelease)
                        {
                            waitForButtonRelease = true;
                        }
                    }
                    break;
                case DEC_Menu:
                    {
                        const oat::app::MenuKeyResult result = decMenu.handleKey(screenInput(), ui);
                        if (result == oat::app::MenuKeyResult::NextScreen)
                        {
                            menu.setNextActive();
                        }
                        else if (result == oat::app::MenuKeyResult::WaitForRelease)
                        {
                            waitForButtonRelease = true;
                        }
                    }
                    break;
    #if SUPPORT_POINTS_OF_INTEREST == 1
                case POI_Menu:
                    {
                        const oat::app::MenuKeyResult result
                            = oat::app::poiMenu.handleKey(screenInput(), *ui.read, *ui.motion, ui.read->isNorthernHemisphere());
                        if (result == oat::app::MenuKeyResult::NextScreen)
                        {
                            menu.setNextActive();
                        }
                        else if (result == oat::app::MenuKeyResult::WaitForRelease)
                        {
                            waitForButtonRelease = true;
                        }
                    }
                    break;
    #else
                case Home_Menu:
                    {
                        oat::types::Button homeKey = oat::types::Button::None;
                        if ((menuButtons != nullptr) && menuButtons->keyChanged(&homeKey))
                        {
                            const oat::app::MenuKeyResult result = homeMenu.handleKey(homeKey, *ui.motion);
                            if (result == oat::app::MenuKeyResult::NextScreen)
                            {
                                menu.setNextActive();
                            }
                            else if (result == oat::app::MenuKeyResult::WaitForRelease)
                            {
                                waitForButtonRelease = true;
                            }
                        }
                    }
                    break;
    #endif

                case HA_Menu:
                    {
                        // The receiver decides which shape the screen has, and the board only knows
                        // that once it is wired, so the first visit puts the screen in its mode.
                        static bool haInitialised = false;
                        if (!haInitialised)
                        {
                            oat::app::haMenu.enter(gpsPort != nullptr);
                            haInitialised = true;
                        }

                        oat::app::HaMenuOutcome haOutcome;
                        const oat::app::MenuKeyResult result = oat::app::haMenu.handleKey(screenInput(), ui, gpsPort, startupAwaitingHa(), haOutcome);

                        if (haOutcome.haStored)
                        {
                            if (menuDisplayPort != nullptr)
                            {
                                menuDisplayPort->writeLine(1, "Stored.");
                            }
                            ui.delay(500);
                            if (!kHasGps)
                            {
                                // Without a receiver, storing the hour angle is also what makes the
                                // mount start tracking; with one, the receiver is already running.
                                ui.motion->startSlewing(TRACKING);
                            }
                        }
                        if (haOutcome.resumeStartup)
                        {
                            if (kHasGuidedStartup)
                            {
                                oat::app::startupWizard.haConfirmed();
                                loopState.inStartup = true;
                            }
                        }

                        if (result == oat::app::MenuKeyResult::NextScreen)
                        {
                            menu.setNextActive();
                        }
                        else if (result == oat::app::MenuKeyResult::WaitForRelease)
                        {
                            waitForButtonRelease = true;
                        }
                    }
                    break;

                case Calibration_Menu:
                    {
                        oat::app::CalibrationOutcome outcome;
                        if (menuDisplayPort != nullptr)
                        {
                            outcome = oat::app::calibrationMenu.handleKey(screenInput(), ui, gyro, *menuDisplayPort, startupAwaitingRoll());
                        }

                        if (outcome.suspendMenuUpdate)
                        {
                            loopState.okToUpdateMenu = false;
                        }
                        if (outcome.resumeMenuUpdate)
                        {
                            loopState.okToUpdateMenu = true;
                        }
                        if (outcome.shutdownGyro)
                        {
                            if (kHasGyro)
                            {
                                gyro->shutdown();
                            }
                        }
                        if (outcome.resumeStartup)
                        {
                            if (kHasGuidedStartup)
                            {
                                oat::app::startupWizard.rollConfirmed();
                                loopState.inStartup = true;
                            }
                        }

                        // The one-off confirmations the screen asked for, painted in order.
                        for (uint8_t i = 0; i < outcome.messageCount; i++)
                        {
                            if ((menuDisplayPort != nullptr) && (outcome.messages[i] != nullptr))
                            {
                                menuDisplayPort->writeLine(1, outcome.messages[i]);
                            }
                            ui.delay(static_cast<int>(outcome.messageDelays[i]));
                        }

                        if (outcome.result == oat::app::MenuKeyResult::NextScreen)
                        {
                            menu.setNextActive();
                        }
                        else if (outcome.result == oat::app::MenuKeyResult::WaitForRelease)
                        {
                            waitForButtonRelease = true;
                        }
                    }
                    break;

    #if FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE
                case Focuser_Menu:
                    {
                        const oat::app::MenuKeyResult result = focusMenu.handleKey(screenInput(), *ui.axes);
                        if (result == oat::app::MenuKeyResult::NextScreen)
                        {
                            menu.setNextActive();
                        }
                        else if (result == oat::app::MenuKeyResult::WaitForRelease)
                        {
                            waitForButtonRelease = true;
                        }
                    }
                    break;
    #endif

                case Control_Menu:
                    {
                        const oat::app::ControlMenuOutcome outcome
                            = oat::app::controlMenu.handleKey(screenInput(), *ui.motion, oat::app::serialHostOwnsDisplay(), startupAwaitingPole());
                        if (outcome.serialChanged)
                        {
                            uiSession.serialControl = outcome.serialActive;
                        }
                        if (outcome.suspendMenuUpdate)
                        {
                            loopState.okToUpdateMenu = false;
                        }
                        if (outcome.resumeMenuUpdate)
                        {
                            loopState.okToUpdateMenu = true;
                        }
                        if (outcome.resumeStartup)
                        {
                            if (kHasGuidedStartup)
                            {
                                oat::app::startupWizard.poleConfirmed();
                                loopState.inStartup = true;
                            }
                        }
                        if (outcome.result == oat::app::MenuKeyResult::NextScreen)
                        {
                            menu.setNextActive();
                        }
                        else if (outcome.result == oat::app::MenuKeyResult::WaitForRelease)
                        {
                            waitForButtonRelease = true;
                        }
                    }
                    break;

                case Status_Menu:
                    {
                        const oat::app::MenuKeyResult result = oat::app::infoMenu.handleKey(screenInput());
                        if (result == oat::app::MenuKeyResult::NextScreen)
                        {
                            menu.setNextActive();
                        }
                        else if (result == oat::app::MenuKeyResult::WaitForRelease)
                        {
                            waitForButtonRelease = true;
                        }
                    }
                    break;
            }
        }

        if (waitForButtonRelease)
        {
            if ((menuButtons != nullptr) && (menuButtons->pressed() != oat::types::Button::None))
            {
                do
                {
                    oat::types::Button waitKey = oat::types::Button::None;
                    if (menuButtons->keyChanged(&waitKey))
                    {
                        if (waitKey == oat::types::Button::None)
                        {
                            break;
                        }
                    }

                    // Make sure tracker can still run while fiddling with menus....
                    ui.tick();
                    serviceInfoDisplay();
                } while (true);
            }
        }

        // Input handled, do output
        menu.setCursor(0, 1);

        if (kHasGuidedStartup && loopState.inStartup)
        {
            if (menuDisplayPort != nullptr)
            {
                oat::app::startupWizard.render(*menuDisplayPort);
            }
        }
        else
        {
            if (!uiSession.serialControl)
            {
                // For some strange reason, a switch statement here causes a crash and reboot....
                int activeMenu = menu.getActive();
                if (activeMenu == RA_Menu)
                {
                    if (menuDisplayPort != nullptr)
                    {
                        raMenu.render(ui, *menuDisplayPort);
                    }
                }
                else if (activeMenu == DEC_Menu)
                {
                    if (menuDisplayPort != nullptr)
                    {
                        decMenu.render(ui, *menuDisplayPort);
                    }
                }
    #if SUPPORT_POINTS_OF_INTEREST == 1
                else if (activeMenu == POI_Menu)
                {
                    if (menuDisplayPort != nullptr)
                    {
                        oat::app::poiMenu.render(*ui.read, *menuDisplayPort);
                    }
                }
    #else
                else if (activeMenu == Home_Menu)
                {
                    if (menuDisplayPort != nullptr)
                    {
                        homeMenu.render(*ui.motion, *menuDisplayPort);
                    }
                }
    #endif
                else if (activeMenu == HA_Menu)
                {
                    if (menuDisplayPort != nullptr)
                    {
                        oat::app::haMenu.render(*ui.read, *menuDisplayPort);
                    }
                }
                else if (activeMenu == Control_Menu)
                {
                    if (menuDisplayPort != nullptr)
                    {
                        oat::app::controlMenu.render(*ui.read, oat::app::serialHostOwnsDisplay(), ui.clock->now(), *menuDisplayPort);
                    }
                }
                else if (activeMenu == Calibration_Menu)
                {
                    if (menuDisplayPort != nullptr)
                    {
                        oat::app::calibrationMenu.render(ui, gyro, *menuDisplayPort);
                    }
                }

    #if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
                else if (activeMenu == Focuser_Menu)
                {
                    if (menuDisplayPort != nullptr)
                    {
                        focusMenu.render(*ui.axes, *menuDisplayPort);
                    }
                }
    #endif

                else if (activeMenu == Status_Menu)
                {
                    if (menuDisplayPort != nullptr)
                    {
                        const oat::app::InfoMenuEnvironment environment = oat::app::infoEnvironment();
                        oat::app::infoMenu.render(*ui.read, *ui.config, *ui.siteTime, environment, ui.clock->now(), *menuDisplayPort);
                    }
                }
            }
        }
    }
}

#else

// No display present.
}  // namespace
}  // namespace oat
}  // namespace app

namespace oat
{
namespace app
{
void menuLoop()
{
    serialLoop();
}

#endif
}  // namespace app
}  // namespace oat
