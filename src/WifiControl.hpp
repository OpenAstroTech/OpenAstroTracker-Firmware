#pragma once

#if (WIFI_ENABLED == 1)
    #include "WiFiServer.h"
    #include "WiFiUdp.h"
    #include "WiFiClient.h"

    #ifdef ESP32
        #include <WiFi.h>
        #include <WiFiSTA.h>
    #endif

    #include "core/WifiSettingsRules.hpp"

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
    String getSettingsReply();
    // :XSWL#, :XGWL#, :XGWL<n>#
    bool startNetworkScan();
    String getScanState();
    bool getScanEntry(int index, String &reply);

  private:
    void startInfrastructureMode();
    bool startAccessPointMode();
    void infraToAPFailover();
    void joinNetwork(int slot);
    void stationLoop();
    void scanLoop();
    bool beginScan();
    int connectedSlot() const;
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
    bool _discardToTerminator = false;  // True after an overflow until the next '#'

    unsigned long _infraStart = 0;
    unsigned long _infraWait  = 30000;  // Failover after this time without a connection after start
    bool _failedOver          = false;  // true once failover mode has switched to the access point
    int _joinSlot             = -1;     // Network slot being joined or joined
    bool _joinProgress        = false;  // A non-failure status was seen since the join
    enum class ScanState
    {
        None,
        Running,
        Done,
        Failed
    };
    ScanState _scanState        = ScanState::None;
    int _scanTries              = 0;
    unsigned long _scanStart    = 0;
    unsigned long _scanRetryAt  = 0;  // Start the next try after a short wait; 0 = a try runs
    unsigned long _scanBegan    = 0;
    wifi_mode_t _scanModeBefore = WIFI_MODE_NULL;
    oat::core::wifi::ScanList _scanList;
    unsigned long _joinStart                 = 0;
    unsigned long _joinWait                  = 15000;  // Try the next network when a join takes longer
    unsigned long _failWait                  = 2000;   // "No SSID" moves on after this time (a wrong key: _joinWait)
    static constexpr size_t _defaultCapacity = 32;
    static constexpr size_t _maxCapacity     = 160;  // :XSWK<n>,# with a hex-encoded 63-character key needs 134
};

extern WifiControl wifiControl;

    #if defined(ESP32) && (WIFI_OTA_ENABLED == 1)
// True when the Wi-Fi OTA endpoint (port 3232, /ota) started.
bool isWifiOtaRunning();
// Confirms a trial OTA image after 60 s with Wi-Fi up and the OTA server running. Call from the main loop.
void checkOtaAutoConfirm();
    #endif

#endif  // WIFI_ENABLED
