#include "types/MathUtil.hpp"
#include "Configuration.hpp"
#include "app/MountConfigBuilder.hpp"
#include "app/MountExecutor.hpp"
#include "adapters/MeadeCommandAdapter.hpp"

#if TEST_VERIFY_MODE == 1

    #include "hal/arduino/FreeMemory.hpp"

/// `case label: return value` — the table builder's shorthand, moved here with its only user.
    #define CASERETURN(c, r)                                                                                                               \
        case c:                                                                                                                            \
            return r

namespace
{
/// The next `splitChar`-separated field of `cursor`, which it advances past.
///
/// Moved here from `Utility.cpp`, where it built a heap array of every field: this console is its
/// only caller and it walks the fields in order, so a cursor does the same job without allocating.
/// Returns an empty `String` when the input is exhausted, which is the sentinel the array ended in.
String nextField(String &cursor, char splitChar)
{
    if (cursor.length() == 0)
    {
        return String();
    }

    const int separator = cursor.indexOf(splitChar);
    if (separator < 0)
    {
        const String field = cursor;
        cursor             = String();
        return field;
    }

    const String field = cursor.substring(0, separator);
    cursor             = cursor.substring(separator + 1);
    return field;
}

}  // namespace

    // The bring-up screen reads the menu ports and runs the driver UART test, both of which the
    // composition root owns now.
    #include "app/BoardWiring.hpp"

    #include "MappedDict.hpp"
    #include "app/test/TestMenu.hpp"

TestMenu *TestMenu::_currentMenu               = nullptr;
TestMenuItem *TestMenu::_backItem              = nullptr;
testMenuState_t TestMenu::_menuState           = testMenuState_t::CLEAR;
testMenuInternalState TestMenu::_internalState = testMenuInternalState::IDLE;

inline testMenuInternalState operator|=(testMenuInternalState &a, testMenuInternalState b)
{
    return a = static_cast<testMenuInternalState>(static_cast<int>(a) | static_cast<int>(b));
};

inline testMenuInternalState operator|=(testMenuInternalState &a, int b)
{
    return a = static_cast<testMenuInternalState>(static_cast<int>(a) | b);
};

long TestMenu::_targetRA  = 0;
long TestMenu::_startRA   = 0;
long TestMenu::_targetDEC = 0;
long TestMenu::_startDEC  = 0;
long TestMenu::_startAZ   = 0;
long TestMenu::_targetAZ  = 0;
long TestMenu::_startALT  = 0;
long TestMenu::_targetALT = 0;

String getMenuLabel(menuText_t labelId)
{
    switch (labelId)
    {
        CASERETURN(MENU_BACK, F("Back"));
        CASERETURN(MENU_CONNECT_RA, F("Connect to RA Driver"));
        CASERETURN(MENU_CONNECT_DEC, F("Connect to DEC Driver"));
        CASERETURN(MENU_CONNECT_ALT, F("Connect to ALT Driver"));
        CASERETURN(MENU_CONNECT_AZ, F("Connect to AZ Driver"));
        CASERETURN(MENU_CONNECT_FOC, F("Connect to FOCUS Driver"));
        CASERETURN(MENU_PRIMARY_RA_CW, F("Move RA Axis 1h clockwise"));
        CASERETURN(MENU_PRIMARY_RA_CCW, F("Move RA Axis 1h counter-clockwise"));
        CASERETURN(MENU_PRIMARY_DEC_UP, F("Move DEC Axis 15deg up"));
        CASERETURN(MENU_PRIMARY_DEC_DOWN, F("Move DEC Axis 15deg down"));
        CASERETURN(MENU_TOGGLE_TRK, F("Stop/Start Tracking"));
        CASERETURN(MENU_SECONDARY_RATE_1, F("Set distance to 0.1 arcmin"));
        CASERETURN(MENU_SECONDARY_RATE_2, F("Set distance to 0.5 arcmin"));
        CASERETURN(MENU_SECONDARY_RATE_3, F("Set distance to 2 arcmin"));
        CASERETURN(MENU_SECONDARY_RATE_4, F("Set distance to 5 arcmin"));
        CASERETURN(MENU_SECONDARY_RATE_5, F("Set distance to 15 arcmin"));
        CASERETURN(MENU_SECONDARY_ALT_UP, F("Move ALT Axis Up"));
        CASERETURN(MENU_SECONDARY_ALT_DOWN, F("Move ALT Axis Down"));
        CASERETURN(MENU_SECONDARY_AZ_LEFT, F("Move AZ Axis Left"));
        CASERETURN(MENU_SECONDARY_AZ_RIGHT, F("Move AZ Axis Right"));
        CASERETURN(MENU_FACTORY_RESET, F("Factory Reset (Erase EEPROM)"));
        CASERETURN(MENU_PASSTHROUGH_COMMAND, F("Issue LX200 Command"));
        CASERETURN(MENU_MAIN_LIST_HARDWARE, F("List Hardware"));
        CASERETURN(MENU_MAIN_CONNECT_DRIVERS, F("Connect Drivers"));
        CASERETURN(MENU_MAIN_PRIMARY_AXIS_MOVES, F("Primary Axis Moves (RA/DEC)"));
        CASERETURN(MENU_MAIN_SECONDARY_AXIS_MOVES, F("Secondary Axis Moves (ALT/AZ)"));
        CASERETURN(MENU_PRIMARY_SET_HOME, F("Set current as Home"));
        CASERETURN(MENU_PRIMARY_GO_HOME, F("Go Home"));
        default:
            return F("Unknown");
    }
}

String getMenuAction(menuText_t labelId)
{
    switch (labelId)
    {
        CASERETURN(MENU_BACK, F("Action:Back"));
        CASERETURN(MENU_CONNECT_RA, F("Action:Connect|RA"));
        CASERETURN(MENU_CONNECT_DEC, F("Action:Connect|DEC"));
        CASERETURN(MENU_CONNECT_ALT, F("Action:Connect|ALT"));
        CASERETURN(MENU_CONNECT_AZ, F("Action:Connect|AZ"));
        CASERETURN(MENU_CONNECT_FOC, F("Action:Connect|FOC"));
        CASERETURN(MENU_PRIMARY_RA_CW, F("Action:MoveRAAxis|CW"));
        CASERETURN(MENU_PRIMARY_RA_CCW, F("Action:MoveRAAxis|CCW"));
        CASERETURN(MENU_PRIMARY_SET_HOME, F("Action:SetHome"));
        CASERETURN(MENU_PRIMARY_GO_HOME, F("Action:GoHome"));
        CASERETURN(MENU_PRIMARY_DEC_UP, F("Action:MoveDECAxis|UP"));
        CASERETURN(MENU_PRIMARY_DEC_DOWN, F("Action:MoveDECAxis|DOWN"));
        CASERETURN(MENU_TOGGLE_TRK, F("Action:ToggleTRK"));

        CASERETURN(MENU_SECONDARY_RATE_1, F("Action:SetSecDist|0.1"));
        CASERETURN(MENU_SECONDARY_RATE_2, F("Action:SetSecDist|0.5"));
        CASERETURN(MENU_SECONDARY_RATE_3, F("Action:SetSecDist|2"));
        CASERETURN(MENU_SECONDARY_RATE_4, F("Action:SetSecDist|5"));
        CASERETURN(MENU_SECONDARY_RATE_5, F("Action:SetSecDist|15"));

        CASERETURN(MENU_SECONDARY_ALT_UP, F("Action:MoveALTAxis|UP"));
        CASERETURN(MENU_SECONDARY_ALT_DOWN, F("Action:MoveALTAxis|DOWN"));
        CASERETURN(MENU_SECONDARY_AZ_LEFT, F("Action:MoveAZAxis|LEFT"));
        CASERETURN(MENU_SECONDARY_AZ_RIGHT, F("Action:MoveAZAxis|RIGHT"));
        CASERETURN(MENU_FACTORY_RESET, F("Action:FactoryReset"));
        CASERETURN(MENU_PASSTHROUGH_COMMAND, F("Action:PassthroughCmd"));
        CASERETURN(MENU_MAIN_LIST_HARDWARE, F("Action:ListHardware"));
        CASERETURN(MENU_MAIN_CONNECT_DRIVERS, F("Submenu:ConnectDrivers"));
        CASERETURN(MENU_MAIN_PRIMARY_AXIS_MOVES, F("Submenu:PrimaryAxisMoves"));
        CASERETURN(MENU_MAIN_SECONDARY_AXIS_MOVES, F("Submenu:SecondaryAxisMoves"));
        default:
            return F("Unknown");
    }
}
TestMenuItem::TestMenuItem(menuText_t labelId, TestMenu *subMenu)
{
    _key       = -1;
    _label     = getMenuLabel(labelId);
    _action    = getMenuAction(labelId);
    _isSubMenu = subMenu != nullptr;
    _subMenu   = subMenu;
}

void TestMenuItem::display() const
{
    Serial.print("  [");
    Serial.print(_key);
    Serial.print("] ");
    Serial.println(_label);
}

int TestMenuItem::getKey() const
{
    return _key;
}

void TestMenuItem::setKey(int key)
{
    _key = key;
}

String TestMenuItem::getAction() const
{
    return _action;
}

TestMenu *TestMenuItem::getSubMenu() const
{
    return _subMenu;
}

void TestMenu::setParentMenu(TestMenu *parentMenu)
{
    _parentMenu = parentMenu;
}

TestMenu::TestMenu(int level, String name, String parent, TestMenuItem *choices, int numChoices, TestMenu *parentMenu)
{
    _lastTick          = 0;
    _level             = level;
    _name              = name;
    _parent            = parent;
    _choices           = choices;
    _numChoices        = numChoices;
    _parentMenu        = parentMenu;
    _secondaryDistance = 1;
    if (_currentMenu == nullptr)
    {
        static TestMenuItem backItem(MENU_BACK);
        _backItem = &backItem;
        TestMenu::_backItem->setKey(0);
    }
    _currentMenu = this;  // Set the last created menu as the current menu
    for (int i = 0; i < _numChoices; i++)
    {
        if (_choices[i].getSubMenu() != nullptr)
        {
            _choices[i].getSubMenu()->setParentMenu(this);
        }
    }
}
String getComponent(const String &comp)
{
    MappedDict<String, String>::DictEntry_t lookupTable[] = {
        {F("AUTO_AZ_ALT"), F("AZ and ALT steppers (AutoPA)")},
        {F("AUTO_AZ"), F("AZ stepper")},
        {F("AUTO_ALT"), F("ALT stepper")},
        {F("GPS"), F("GPS receiver")},
        {F("GYRO"), F("Digital Level")},
        {F("LCD_KEYPAD"), F("LCD display and keypad")},
        {F("LCD_I2C_MCP23008"), F("LCD display (MCP23008)")},
        {F("LCD_I2C_MCP23017"), F("LCD display (MCP23017)")},
        {F("LCD_JOY_I2C_SSD1306"), F("LCD display (SSD1306) with joystick")},
        {F("INFO_I2C_SSD1306_128x64"), F("Info display (SSD1306)")},
        {F("INFO_UNKNOWN"), F("Info display (unknown type)")},
        {F("FOC"), F("Focuser stepper")},
        {F("HSAH"), F("RA Hall Sensor Auto-Homing")},
        {F("HSAV"), F("DEC Hall Sensor Auto-Homing")},
        {F("ENDSW_RA"), F("End switches on RA")},
        {F("ENDSW_DEC"), F("End switches on DEC")},
        {F("ENDSW_RA_DEC"), F("End switches on RA and DEC")},
    };
    auto driverLookup = MappedDict<String, String>(lookupTable, oat::types::arraySize(lookupTable));

    String rtn;
    if (driverLookup.tryGet(comp, &rtn))
    {
        return rtn;
    }
    return F("Unknown component");
}

void printStepperInfo(oat::ports::StepperAxis axis, String info)
{
    String cursor = info;
    Serial.println(axis == oat::ports::RA_STEPS ? "RA Info" : "DEC Info");
    Serial.println(F("--------"));
    Serial.print(F("       Stepper type: "));
    Serial.println(nextField(cursor, '|'));
    Serial.print(F("               Gear: "));
    Serial.print(nextField(cursor, '|'));
    Serial.println(F("-tooth"));
    const String stepsPerRevolution = nextField(cursor, '|');
    if (stepsPerRevolution == "400")
    {
        Serial.println(F("         Resolution: 0.9 deg (400 steps/revolution)"));
    }
    else if (stepsPerRevolution == "200")
    {
        Serial.println(F("         Resolution: 1.8 deg (200 steps/revolution)"));
    }
    else
    {
        Serial.print(F("         Resolution: "));
        Serial.print(stepsPerRevolution);
        Serial.println(F(" steps/revolution"));
    }
    const oat::core::MountConfig motion = oat::app::buildMountConfig();

    Serial.print(F("    Slew Microsteps: "));
    Serial.println(axis == oat::ports::RA_STEPS ? motion.raSlewMicrosteps : motion.decSlewMicrosteps);
    if (axis == oat::ports::RA_STEPS)
    {
        Serial.print(F("Tracking Microsteps: "));
        Serial.println(motion.raTrackingMicrosteps());
        Serial.print(F("     Tracking Speed: "));
        Serial.println(ui.config->getSpeed(TRACKING));
    }
    else
    {
        Serial.print(F(" Guiding Microsteps: "));
        Serial.println(motion.decGuidingMicrosteps());
    }

    Serial.print(F("       Steps/degree: "));
    Serial.println(ui.config->getStepsPerDegree(axis));
}

void TestMenu::listHardware() const
{
    Serial.println(F("Firmware is configured to support these hardware components:"));
    String cursor = String(ui.read->getMountHardwareInfo());
    int index     = 0;
    Serial.print(F("              Mount: "));
    #ifdef OAM
    Serial.println(F("OpenAstroMount (OAM)"));
    #else
        #ifdef OAE
    Serial.println(F("OpenAstroExplorer (OAE)"));
        #else
    Serial.println(F("OpenAstroTracker (OAT)"));
        #endif
    #endif

    while (true)
    {
        const String field = nextField(cursor, ',');
        if (field.length() == 0)
        {
            break;
        }

        switch (index)
        {
            case 0:
                Serial.print(F("              Board: "));
                Serial.println(field);
                Serial.print(F("    Stepper library: "));
    #ifdef NEW_STEPPER_LIB
                Serial.println(F("InterruptAccelStepper (new)"));
    #else
                Serial.println(F("AccelStepper (old)"));
    #endif
                break;
            case 1:
                printStepperInfo(oat::ports::RA_STEPS, field);
                break;
            case 2:
                printStepperInfo(oat::ports::DEC_STEPS, field);
                Serial.println(F("Add-Ons"));
                Serial.println(F("--------"));
                break;
            default:
                if (!field.startsWith("NO_"))
                {
                    String component = getComponent(field);
                    Serial.print(F("          Component: "));
                    Serial.println(component);
                }
                break;
        }
        index++;
    }
}

void TestMenu::connectDriver(String axisStr)
{
    #if RA_DRIVER_TYPE == DRIVER_TYPE_TMC2209_UART || DEC_DRIVER_TYPE == DRIVER_TYPE_TMC2209_UART                                          \
        || AZ_DRIVER_TYPE == DRIVER_TYPE_TMC2209_UART || ALT_DRIVER_TYPE == DRIVER_TYPE_TMC2209_UART                                       \
        || FOCUS_DRIVER_TYPE == DRIVER_TYPE_TMC2209_UART
    uint16_t current = 0;
    Serial.print(F("Connecting to "));
    Serial.print(axisStr);
    Serial.print(F(" driver...."));
    bool connected = connectToDriver(axisStr.c_str(), &current);
    Serial.println(connected ? "OK" : "FAIL");
    if (connected)
    {
        Serial.print(F("Stepper is configured to use: "));
        Serial.println(String(current) + " mA");
    }
    #else
    Serial.print(F("ERROR: Can only connect to TMC2209 UART drivers."));
    #endif
}

void TestMenu::onCommandReceived(String s)
{
    Serial.println(s);
    if (s.startsWith(":") && s.endsWith("#"))
    {
        s = s.substring(0, s.length() - 1);
    }

    const char *reply = MeadeCommandAdapter::instance()->processCommand(s);

    if (reply[0] != '\0')
    {
        Serial.println(F("-- Command Response --------"));
        Serial.println(reply);
        Serial.println(F("----------------------------"));
    }
}

void TestMenu::onKeyPressed(int key)
{
    if ((key == TestMenu::_backItem->getKey()) && (_parentMenu))
    {
        _currentMenu = _parentMenu;
        _currentMenu->display();
        return;
    }

    Serial.println();
    for (int i = 0; i < _numChoices; i++)
    {
        if (_choices[i].getKey() == key)
        {
            if (_choices[i].getAction().startsWith("Submenu:"))
            {
                _currentMenu = _choices[i].getSubMenu();
                _currentMenu->display();
                return;
            }
            String cmd       = _choices[i].getAction();
            int sep          = cmd.indexOf(':');
            String verb      = cmd.substring(0, sep);
            String action    = cmd.substring(sep + 1);
            String actionArg = "";
            int argSep       = action.indexOf('|');
            if (argSep > 0)
            {
                actionArg = action.substring(argSep + 1);
                action    = action.substring(0, argSep);
            }
            if (verb == "Action")
            {
                if (action == F("ListHardware"))
                {
                    listHardware();
                    _currentMenu->display();
                }
                else if (action.startsWith("Connect"))
                {
                    connectDriver(actionArg);
                }
                else if (action == F("SetHome"))
                {
                    ui.motion->setHome(false);
                    _currentMenu->display();
                }
                else if (action == F("GoHome"))
                {
                    _startDEC  = ui.read->getCurrentStepperPosition(oat::ports::DEC_STEPS);
                    _startRA   = ui.read->getCurrentStepperPosition(oat::ports::RA_STEPS);
                    _targetDEC = 0;
                    _targetRA  = 0;
                    ui.motion->startSlewingToHome();
                    _internalState |= (DISPLAY_RA | DISPLAY_DEC);
                }
                else if (action == F("SetSecDist"))
                {
                    _secondaryDistance = actionArg.toFloat();
                    _currentMenu->display();
                }
                else if (action == F("MoveRAAxis"))
                {
                    long stepsPerDegree = ui.config->getStepsPerDegree(oat::ports::RA_STEPS);
                    String output       = F("Moving RA axis by 1hr (15 degrees, ");
                    output += stepsPerDegree * 15;
                    output += " steps) " + actionArg;
                    Serial.println(output);
                    TestMenu::_startRA  = ui.read->getCurrentStepperPosition(oat::ports::RA_STEPS);
                    long steps          = (actionArg == "CCW" ? -1 : 1) * stepsPerDegree * 15;
                    TestMenu::_targetRA = TestMenu::_startRA + steps;
                    ui.motion->moveStepperBy(oat::ports::RA_STEPS, steps);
                    _internalState |= DISPLAY_RA;
                }
                else if (action == F("MoveDECAxis"))
                {
                    long stepsPerDegree = ui.config->getStepsPerDegree(oat::ports::DEC_STEPS);
                    String output       = F("Moving DEC axis by 15 degrees (");
                    output += stepsPerDegree * 15;
                    output += " steps) " + actionArg;
                    Serial.println(output);
                    TestMenu::_startDEC  = ui.read->getCurrentStepperPosition(oat::ports::DEC_STEPS);
                    long steps           = (actionArg == "DOWN" ? -1 : 1) * stepsPerDegree * 15;
                    TestMenu::_targetDEC = TestMenu::_startDEC + steps;
                    ui.motion->moveStepperBy(oat::ports::DEC_STEPS, steps);
                    _internalState |= DISPLAY_DEC;
                }
    #if AZ_STEPPER_TYPE != STEPPER_TYPE_NONE
                else if (action == F("MoveAZAxis"))
                {
                    String output = String(F("Moving AZ axis by ")) + String(_secondaryDistance, 1) + String(F(" arcMins ("));
                    output += String(AZIMUTH_STEPS_PER_ARC_MINUTE * _secondaryDistance, 0) + " steps) " + actionArg;
                    Serial.println(output);
                    float arcmins       = actionArg == "LEFT" ? _secondaryDistance : -_secondaryDistance;
                    TestMenu::_startAZ  = ui.read->getCurrentStepperPosition(oat::ports::AZIMUTH_STEPS);
                    TestMenu::_targetAZ = TestMenu::_startAZ + arcmins * AZIMUTH_STEPS_PER_ARC_MINUTE;
                    ui.axes->moveBy(oat::ports::AZIMUTH_STEPS, arcmins);
                    _internalState |= DISPLAY_AZ;
                }
    #endif
    #if ALT_STEPPER_TYPE != STEPPER_TYPE_NONE
                else if (action == F("MoveALTAxis"))
                {
                    String output = String(F("Moving ALT axis by ")) + String(_secondaryDistance, 1) + String(F(" arcMins ("));
                    output += String(ALTITUDE_STEPS_PER_ARC_MINUTE * _secondaryDistance, 0) + " steps) " + actionArg;
                    Serial.println(output);
                    float arcmins        = actionArg == "UP" ? _secondaryDistance : -_secondaryDistance;
                    TestMenu::_startALT  = ui.read->getCurrentStepperPosition(oat::ports::ALTITUDE_STEPS);
                    TestMenu::_targetALT = TestMenu::_startALT + arcmins * ALTITUDE_STEPS_PER_ARC_MINUTE;
                    ui.axes->moveBy(oat::ports::ALTITUDE_STEPS, arcmins);
                    _internalState |= DISPLAY_ALT;
                }
    #endif
                else if (action == F("ToggleTRK"))
                {
                    if (ui.motion->isSlewingTRK())
                    {
                        ui.motion->stopSlewing(TRACKING);
                        Serial.println(F("Tracking stopped."));
                    }
                    else
                    {
                        ui.motion->startSlewing(TRACKING);
                        Serial.println(F("Tracking started."));
                    }
                    _currentMenu->display();
                }
                else if (action == F("FactoryReset"))
                {
                    ui.config->clearConfiguration();
                    Serial.println(F("app::MountExecutor reset, EEPROM erased."));
                    _currentMenu->display();
                }
                else if (action == F("PassthroughCmd"))
                {
                    Serial.print(F("Enter LX200-OAT command to send to mount: "));
                    TestMenu::setMenuState(testMenuState_t::WAITING_ON_COMMAND);
                }
            }
            if (TestMenu::getMenuState() == testMenuState_t::CLEAR)
            {
                _currentMenu->display();
            }
            return;
        }
    }
    Serial.println(F("Invalid key pressed."));

    _currentMenu->display();
}

void TestMenu::displayStepperPos() const
{
    char buffer[64];
    snprintf_P(buffer,
               sizeof(buffer),
               (const char *) F("  RA: %8ld%c   ALT: %8ld%c   TRK: %8ld%c"),
               ui.read->getCurrentStepperPosition(oat::ports::RA_STEPS),
               ui.read->isAxisRunning(oat::ports::RA_STEPS) ? '^' : ' ',
               ui.read->getCurrentStepperPosition(oat::ports::ALTITUDE_STEPS),
               ui.read->isAxisRunning(oat::ports::ALTITUDE_STEPS) ? '^' : ' ',
               ui.read->getCurrentStepperPosition(TRACKING),
               ui.motion->isSlewingTRK() ? '^' : ' ');
    Serial.println(buffer);

    snprintf_P(buffer,
               sizeof(buffer),
               (const char *) F(" DEC: %8ld%c    AZ: %8ld%c   FOC: %8ld%c"),
               ui.read->getCurrentStepperPosition(oat::ports::DEC_STEPS),
               ui.read->isAxisRunning(oat::ports::DEC_STEPS) ? '^' : ' ',
               ui.read->getCurrentStepperPosition(oat::ports::AZIMUTH_STEPS),
               ui.read->isAxisRunning(oat::ports::AZIMUTH_STEPS) ? '^' : ' ',
               ui.read->getCurrentStepperPosition(oat::ports::FOCUS_STEPS),
               ui.read->isAxisRunning(oat::ports::FOCUS_STEPS) ? '^' : ' ');
    Serial.println(buffer);
}

void TestMenu::display() const
{
    Serial.println("");

    if (_level == 0)
    {
        Serial.println(F("**************************************"));
    #ifdef OAM
        Serial.println(F("*** OpenAstroMount (OAM) Test Menu ***"));
    #else
        #ifdef OAE
        Serial.println(F("*** OpenAstroExplorer (OAE) Test Menu ***"));
        #else
        Serial.println(F("** OpenAstroTracker (OAT) Test Menu **"));
        #endif
    #endif
        Serial.print(F("************* "));
        Serial.print(freeMemory());
        Serial.println(F(" bytes *************"));
        displayStepperPos();
        Serial.println(F("**************************************"));
    }
    else
    {
        Serial.print(F("---------------- "));
        Serial.print(freeMemory());
        Serial.println(F(" bytes -------------"));
        displayStepperPos();
        Serial.println(F("-----------------------------------------"));
        Serial.print("  ");
        Serial.print(_name);
        Serial.println(F(" Menu"));
        Serial.println(F("--------------------------"));
    }

    for (int i = 0; i < _numChoices; i++)
    {
        _choices[i].setKey(i + 1);
        _choices[i].display();
    }

    if (_parentMenu)
    {
        Serial.println();
        TestMenu::_backItem->display();
    }
    Serial.print(F("Your choice:"));
}

void TestMenu::tick()
{
    if (millis() > _lastTick + 250)
    {
        _lastTick = millis();
        if (_internalState != testMenuInternalState::IDLE)
        {
            if (_internalState & DISPLAY_RA)
            {
                Serial.print(F("RA : "));
                Serial.print(ui.read->getCurrentStepperPosition(oat::ports::RA_STEPS));
                Serial.print(" (");
                Serial.print(String(100.0 * (ui.read->getCurrentStepperPosition(oat::ports::RA_STEPS) - TestMenu::_startRA)
                                        / (TestMenu::_targetRA - TestMenu::_startRA),
                                    0));
                Serial.print(F("%)   "));
                if (!ui.read->isAxisRunning(oat::ports::RA_STEPS))
                {
                    _internalState = static_cast<testMenuInternalState>(static_cast<int>(_internalState) & ~static_cast<int>(DISPLAY_RA));
                }
            }

            if (_internalState & DISPLAY_DEC)
            {
                Serial.print(F("DEC: "));
                Serial.print(ui.read->getCurrentStepperPosition(oat::ports::DEC_STEPS));
                Serial.print(" (");
                Serial.print(String(100.0 * (ui.read->getCurrentStepperPosition(oat::ports::DEC_STEPS) - TestMenu::_startDEC)
                                        / (TestMenu::_targetDEC - TestMenu::_startDEC),
                                    0));
                Serial.print(F("%)   "));
                if (!ui.read->isAxisRunning(oat::ports::DEC_STEPS))
                {
                    _internalState = static_cast<testMenuInternalState>(static_cast<int>(_internalState) & ~static_cast<int>(DISPLAY_DEC));
                }
            }

    #if AZ_STEPPER_TYPE != STEPPER_TYPE_NONE
            if (_internalState & DISPLAY_AZ)
            {
                Serial.print(F("AZ: "));
                Serial.print(ui.read->getCurrentStepperPosition(oat::ports::AZIMUTH_STEPS));
                Serial.print(" (");
                Serial.print(String(100.0 * (ui.read->getCurrentStepperPosition(oat::ports::AZIMUTH_STEPS) - TestMenu::_startAZ)
                                        / (TestMenu::_targetAZ - TestMenu::_startAZ),
                                    0));
                Serial.print(F("%)   "));
                if (!ui.read->isAxisRunning(oat::ports::AZIMUTH_STEPS))
                {
                    _internalState = static_cast<testMenuInternalState>(static_cast<int>(_internalState) & ~static_cast<int>(DISPLAY_AZ));
                }
            }
    #endif

    #if ALT_STEPPER_TYPE != STEPPER_TYPE_NONE
            if (_internalState & DISPLAY_ALT)
            {
                Serial.print(F("ALT: "));
                Serial.print(ui.read->getCurrentStepperPosition(oat::ports::ALTITUDE_STEPS));
                Serial.print(" (");
                Serial.print(String(100.0 * (ui.read->getCurrentStepperPosition(oat::ports::ALTITUDE_STEPS) - TestMenu::_startALT)
                                        / (TestMenu::_targetALT - TestMenu::_startALT),
                                    0));
                Serial.print(F("%)   "));
                if (!ui.read->isAxisRunning(oat::ports::ALTITUDE_STEPS))
                {
                    _internalState = static_cast<testMenuInternalState>(static_cast<int>(_internalState) & ~static_cast<int>(DISPLAY_ALT));
                }
            }
    #endif

            Serial.println();

            if (_internalState == testMenuInternalState::IDLE)
            {
                _currentMenu->display();
            }
        }
    }
}

testMenuState_t TestMenu::getMenuState()
{
    return TestMenu::_menuState;
}

void TestMenu::setMenuState(testMenuState_t state)
{
    TestMenu::_menuState = state;
}

TestMenu *TestMenu::getCurrentMenu()
{
    return TestMenu::_currentMenu;
}

#endif  // TEST_VERIFY_MODE
