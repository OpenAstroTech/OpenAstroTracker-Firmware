#pragma once

#if TEST_VERIFY_MODE == 1
    #include "testmenu.hpp"
    #include "testmenudef.hpp"
#endif

#include "b_setup.hpp"

#if SUPPORT_SERIAL_CONTROL == 1
    #include "MeadeCommandProcessor.hpp"

void processSerialData();

////////////////////////////////////////////////
// The main loop when under serial control
void serialLoop()
{
    mount.loop();
    mount.displayStepperPositionThrottled();

    #if defined(ESP32)
    processSerialData();
    #endif

    #if (WIFI_ENABLED == 1)
    wifiControl.loop();
    #endif

    #if TEST_VERIFY_MODE == 1
    mainTestMenu.tick();
    #endif
}

    //////////////////////////////////////////////////
    // Event that is triggered when the serial port receives data.
    #ifndef ESP32
void serialEvent()
{
    processSerialData();
}
    #endif

    #if TEST_VERIFY_MODE == 1

void processTestState()
{
    static char buffer[32];
    static unsigned int index = 0;
    switch (TestMenu::getMenuState())
    {
        case testMenuState_t::CLEAR:
            TestMenu::setMenuState(testMenuState_t::WAITING_ON_INPUT);
            break;

        case testMenuState_t::WAITING_ON_INPUT:
            while (Serial.available() > 0)
            {
                if (Serial.readBytes(buffer, 1) == 1)
                {
                    if ((buffer[0] >= '0') && (buffer[0] <= '9'))
                    {
                        Serial.println(buffer[0]);
                        int pressedKey = buffer[0] - '0';
                        TestMenu::getCurrentMenu()->onKeyPressed(pressedKey);
                    }
                }
            }
            break;

        case testMenuState_t::WAITING_ON_COMMAND:
            while (Serial.available() > 0)
            {
                char ch;
                if (Serial.readBytes(&ch, 1) == 1)
                {
                    if (isascii(ch))
                    {
                        buffer[index] = ch;
                        if (ch == '#')
                        {
                            buffer[index + 1] = '\0';
                            TestMenu::getCurrentMenu()->onCommandReceived(buffer);
                            TestMenu::setMenuState(testMenuState_t::WAITING_ON_INPUT);
                            TestMenu::getCurrentMenu()->display();
                            index = 0;
                        }
                        else
                        {
                            index++;
                            if (index > ARRAY_SIZE(buffer) - 1)
                            {
                                Serial.println(F("Buffer overflow, too many chars received"));
                                index = 0;
                            }
                        }
                    }
                }
            }
            break;
    }
}

void processSerialData()
{
    processTestState();
}
    #else
// ESP needs to call this in a loop :_(
void processSerialData()
{
        #if defined(ESP32)
    static char buffer[160];  // :XSWK<n>,# with a hex-encoded 63-character key needs 134
        #else
    static char buffer[20];
        #endif
    static unsigned int index       = 0;
    static bool discardToTerminator = false;  // True after an overflow until the next '#'
    while (Serial.available() > 0)
    {
        if (Serial.readBytes((buffer + index), 1) == 1)
        {
            if (buffer[index] == 0x06)
            {
                // Never part of a command, so it also ends an incomplete or over-long one.
                discardToTerminator = false;
                LOG(DEBUG_SERIAL, "[SERIAL]: Received: ACK request, replying P");
                    // When not debugging, print the result to the serial port .
                    // When debugging, only print the result to Serial if we're on seperate ports.
        #if (DEBUG_LEVEL == DEBUG_NONE) || (DEBUG_SEPARATE_SERIAL == 1)
                Serial.print('P');
        #endif
                index = 0;
            }
            else if (discardToTerminator)
            {
                // The rest of an over-long command (maybe a key) is dropped, never handled or logged as a new command.
                discardToTerminator = (buffer[index] != '#');
            }
            else if (buffer[index] == '#')
            {
                // Ignoring trailing hash
                buffer[index]      = '\0';
                const String inCmd = String(buffer);
                LOG(DEBUG_SERIAL,
                    "[SERIAL]: ReceivedCommand(%d chars): [%s]",
                    inCmd.length(),
                    oat::core::wifi::isSecretCommand(inCmd.c_str()) ? "<Wi-Fi key command>" : inCmd.c_str());

                const char *retVal = MeadeCommandProcessor::instance()->processCommand(inCmd);
                if (retVal[0] != '\0')
                {
                    LOG(DEBUG_SERIAL, "[SERIAL]: RepliedWith:  [%s]", retVal);
                        // When not debugging, print the result to the serial port .
                        // When debugging, only print the result to Serial if we're on seperate ports.
        #if (DEBUG_LEVEL == DEBUG_NONE) || (DEBUG_SEPARATE_SERIAL == 1)
                    Serial.print(retVal);
        #endif
                }
                // Wait for next command
                index = 0;
            }
            else if (buffer[index] >= ' ')
            {
                index++;
                if (index >= sizeof(buffer))
                {
                    LOG(DEBUG_SERIAL, "[SERIAL]: Command buffer overflow! Ignoring received data.");
                    index               = 0;
                    discardToTerminator = true;
                }
            }
        }

        mount.loop();
    }
}

    #endif
#endif
