#pragma once

#if (WIFI_ENABLED == 1)
    #include "WiFiServer.h"
    #include "WiFiUdp.h"
    #include "WiFiClient.h"

    #ifdef ESP32
        #include <WiFi.h>
        #include <WiFiSTA.h>
    #endif

    #define WIFI_UDP_DISCOVERY_PORT 4031

// Forward declarations
class Mount;
class LcdMenu;
class MeadeCommandProcessor;

class WifiControl
{
  public:
    WifiControl(Mount *mount, LcdMenu *lcdMenu);
    void setup();
    void loop();
    String getStatus();

  private:
    void startInfrastructureMode();
    bool startAccessPointMode();
    void infraToAPFailover();
    void tcpLoop();
    void udpLoop();
    void establishServers();
    void clearCmd();
    String getIP();
    wl_status_t _status = WL_DISCONNECTED;
    Mount *_mount;
    LcdMenu *_lcdMenu;
    MeadeCommandProcessor *_cmdProcessor;

    WiFiServer *_tcpServer = nullptr;
    WiFiUDP *_udp          = nullptr;
    WiFiClient client;
    String _currCmd;

    unsigned long _infraStart                = 0;
    unsigned long _infraWait                 = 30000;  // 30 second timeout for
    bool _failedOver                         = false;  // true once failover mode has switched to the access point
    static constexpr size_t _defaultCapacity = 32;
    static constexpr size_t _maxCapacity     = 128;
};

extern WifiControl wifiControl;

    #if defined(ESP32) && (WIFI_OTA_ENABLED == 1)
// True when the Wi-Fi OTA endpoint (port 3232, /ota) started.
bool isWifiOtaRunning();
// Confirms a trial OTA image after 60 s with Wi-Fi up and the OTA server running. Call from the main loop.
void checkOtaAutoConfirm();
    #endif

#endif  // WIFI_ENABLED
