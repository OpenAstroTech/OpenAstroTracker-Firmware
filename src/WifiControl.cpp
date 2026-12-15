#include "../Configuration.hpp"
#include "Utility.hpp"
#include "WifiControl.hpp"
#include "WifiSettings.hpp"
#include "MeadeCommandProcessor.hpp"
#include "Mount.hpp"

#if (WIFI_ENABLED == 1)
    #include <esp_wifi.h>

    #if defined(ESP32) && (WIFI_OTA_ENABLED == 1)
        #include <esp_http_server.h>
        #include <esp_ota_ops.h>
        #include <esp_system.h>
        #include <cstring>

namespace
{
static_assert(sizeof(WIFI_OTA_PASSWORD) > 1, "WIFI_OTA_PASSWORD must not be empty");

esp_err_t rejectOta(httpd_req_t *request, httpd_err_code_t code, const char *message)
{
    httpd_resp_send_err(request, code, message);
    return ESP_FAIL;  // Close the connection, including any unread upload data.
}

// Read-only status checks from the HTTP server task. The handler does not stop motors itself, because Mount is not
// thread-safe.
bool isMountMoving(const Mount *mount)
{
    // Check the RA/DEC steppers too: some moves (for example drift alignment) set no status flag.
    bool moving = mount->isSlewingRAorDEC() || mount->isSlewingTRK() || mount->isFindingHome() || mount->isGuiding()
                  || mount->isAxisRunning(RA_STEPS) || mount->isAxisRunning(DEC_STEPS) || mount->isTrackerOrGuideRunning();
        #if (AZ_STEPPER_TYPE != STEPPER_TYPE_NONE)
    moving = moving || mount->isRunningAZ();
        #endif
        #if (ALT_STEPPER_TYPE != STEPPER_TYPE_NONE)
    moving = moving || mount->isRunningALT();
        #endif
        #if (FOCUS_STEPPER_TYPE != STEPPER_TYPE_NONE)
    moving = moving || mount->isRunningFocus();
        #endif
    return moving;
}

esp_err_t rejectMountMoving(httpd_req_t *request)
{
    httpd_resp_set_status(request, "409 Conflict");
    httpd_resp_sendstr(request, "Stop all motors, including tracking, before an OTA update\n");
    return ESP_FAIL;
}

esp_err_t receiveOta(httpd_req_t *request)
{
    char password[sizeof(WIFI_OTA_PASSWORD)];
    if (httpd_req_get_hdr_value_len(request, "X-OTA-Password") != sizeof(password) - 1
        || httpd_req_get_hdr_value_str(request, "X-OTA-Password", password, sizeof(password)) != ESP_OK
        || strcmp(password, WIFI_OTA_PASSWORD) != 0)
    {
        delay(1000);  // Slows down guessing the password; blocks only this HTTP server task
        return rejectOta(request, HTTPD_401_UNAUTHORIZED, "Invalid OTA password");
    }

    // The flash erase and the reboot interrupt stepping, so accept an update only while all motors are stopped.
    // Checked again for each chunk, because a client can start a move during the upload.
    const Mount *mount = static_cast<const Mount *>(request->user_ctx);
    if (isMountMoving(mount))
    {
        return rejectMountMoving(request);
    }

    const esp_partition_t *partition = esp_ota_get_next_update_partition(nullptr);
    if (!partition || request->content_len == 0 || request->content_len > partition->size)
    {
        return rejectOta(request, HTTPD_400_BAD_REQUEST, "Missing OTA slot, empty image or image too large");
    }

    esp_ota_handle_t handle;
    const esp_err_t result = esp_ota_begin(partition, request->content_len, &handle);
    if (result != ESP_OK)
    {
        if (result == ESP_ERR_OTA_ROLLBACK_INVALID_STATE)
        {
            return rejectOta(request, HTTPD_400_BAD_REQUEST, "Confirm running firmware with :XSOTA# before another update");
        }
        return rejectOta(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not begin OTA");
    }

    char buffer[1024];
    size_t remaining = request->content_len;
    while (remaining > 0)
    {
        const int received = httpd_req_recv(request, buffer, remaining < sizeof(buffer) ? remaining : sizeof(buffer));
        if (received <= 0)
        {
            esp_ota_abort(handle);
            return rejectOta(request, HTTPD_400_BAD_REQUEST, "Upload interrupted or timed out");
        }
        const esp_err_t writeResult = esp_ota_write(handle, buffer, received);
        if (writeResult != ESP_OK)
        {
            esp_ota_abort(handle);
            if (writeResult == ESP_ERR_OTA_VALIDATE_FAILED)
            {
                return rejectOta(request, HTTPD_400_BAD_REQUEST, "Not an ESP32 firmware image");
            }
            return rejectOta(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not write OTA image");
        }
        remaining -= received;
        if (isMountMoving(mount))
        {
            esp_ota_abort(handle);
            return rejectMountMoving(request);
        }
    }

    // esp_ota_end validates the image and frees the handle, even on failure.
    if (esp_ota_end(handle) != ESP_OK)
    {
        return rejectOta(request, HTTPD_400_BAD_REQUEST, "Invalid firmware image");
    }
    // Image verification takes time, so check again before the flash write and the reboot.
    if (isMountMoving(mount))
    {
        return rejectMountMoving(request);
    }
    if (esp_ota_set_boot_partition(partition) != ESP_OK)
    {
        return rejectOta(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not select OTA image");
    }

    httpd_resp_sendstr(request, "Firmware installed. Rebooting.\n");
    delay(250);
    esp_restart();
    return ESP_OK;
}

bool otaServerRunning   = false;
bool accessPointStarted = false;  // Set only when WiFi.softAP() succeeded

void startWifiOta(Mount *mount)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port    = 3232;
    config.stack_size     = 8192;  // receiveOta() buffer plus esp_ota_* flash writes and image verification
    httpd_handle_t server = nullptr;
    esp_err_t result      = httpd_start(&server, &config);
    if (result == ESP_OK)
    {
        httpd_uri_t endpoint = {};
        endpoint.uri         = "/ota";
        endpoint.method      = HTTP_POST;
        endpoint.handler     = receiveOta;
        endpoint.user_ctx    = mount;
        result               = httpd_register_uri_handler(server, &endpoint);
        if (result != ESP_OK)
        {
            httpd_stop(server);
        }
    }
    otaServerRunning = (result == ESP_OK);
    LOG(DEBUG_WIFI, "[WIFI]: OTA server: %s", esp_err_to_name(result));
}

constexpr unsigned long otaAutoConfirmMs = 60000UL;
}  // namespace

bool isWifiOtaRunning()
{
    return otaServerRunning;
}

// Self-test for a trial image: confirm it once it has run for a minute with Wi-Fi up and the OTA server running,
// so that the board can still receive the next update. A crash or reset before that rolls back.
void checkOtaAutoConfirm()
{
    static bool done = false;
    if (done || millis() < otaAutoConfirmMs || !otaServerRunning)
    {
        return;
    }
    if (WiFi.status() != WL_CONNECTED && !accessPointStarted)
    {
        return;
    }

    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK || state != ESP_OTA_IMG_PENDING_VERIFY)
    {
        done = true;  // Nothing to confirm; :XSOTA# remains available
        return;
    }
    // Try once only: repeated flash writes would stall the stepper task. :XSOTA# remains available.
    done = true;
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK)
    {
        LOG(DEBUG_WIFI, "[WIFI]: OTA image confirmed by self-test");
    }
    else
    {
        LOG(DEBUG_WIFI, "[WIFI]: OTA self-test could not confirm the image; use :XSOTA#");
    }
}
    #endif

WifiControl::WifiControl(Mount *mount, LcdMenu *lcdMenu)
{
    _mount   = mount;
    _lcdMenu = lcdMenu;
    clearCmd();
}

void WifiControl::setup()
{
    wifiSettings.load();
    LOG(DEBUG_WIFI, "[WIFI]: Starting up Wifi As Mode %d\n", wifiSettings.active().mode);

    _cmdProcessor = MeadeCommandProcessor::instance();

    // Keep the Wi-Fi driver from saving its own copy of the SSID and keys in NVS.
    WiFi.persistent(false);

    switch (wifiSettings.active().mode)
    {
        case WIFI_MODE_INFRASTRUCTURE:  // startup Infrastructure Mode
            startInfrastructureMode();
            break;
        case WIFI_MODE_AP_ONLY:  // startup AP mode
            startAccessPointMode();
            break;
        case WIFI_MODE_ATTEMPT_INFRASTRUCTURE_FAIL_TO_AP:  // Attempt Infra, fail over to AP
            startInfrastructureMode();
            _infraStart = millis();
            // Time to try every saved network once before the failover, at least 30 s.
            {
                unsigned long networkCount = 0;
                for (const oat::core::wifi::Network &network : wifiSettings.active().networks)
                {
                    if (network.ssid[0] != '\0')
                    {
                        networkCount++;
                    }
                }
                _infraWait = max(30000UL, networkCount * (_joinWait + 5000UL));
            }
            break;
        case WIFI_MODE_DISABLED:  // Disabled
            WiFi.mode(WIFI_OFF);
            btStop();
            break;
    }

    #if defined(ESP32) && (WIFI_OTA_ENABLED == 1)
    if (wifiSettings.active().mode != WIFI_MODE_DISABLED)
    {
        startWifiOta(_mount);
    }
    #endif
}

void WifiControl::startInfrastructureMode()
{
    LOG(DEBUG_WIFI, "[WIFI]: Starting Infrastructure Mode Wifi");
    const WifiConfig &settings = wifiSettings.active();
    LOG(DEBUG_WIFI, "[WIFI]:    with host name: %s", settings.hostname);

    #if defined(ESP32)
    WiFi.setHostname(settings.hostname);
    #endif
    WiFi.mode(WIFI_STA);
    _joinSlot = -1;  // The loop joins the first saved network
}

void WifiControl::joinNetwork(int slot)
{
    const oat::core::wifi::Network &network = wifiSettings.active().networks[slot];
    LOG(DEBUG_WIFI, "[WIFI]: Joining slot %d, SSID %s, %s", slot, network.ssid, network.key[0] != '\0' ? "key set" : "open network");
    _joinSlot     = slot;
    _joinStart    = millis();
    _joinProgress = false;
    WiFi.begin(network.ssid, network.key);
}

// Tries the saved networks by name, in slot order. The driver searches for the SSID itself, so hidden networks work
// too. A network that is not in range or refuses the join moves on to the next one: none blocks the others.
// (An asynchronous scan to pick the strongest network was tried: on the OAE its scans often did not finish.)
void WifiControl::stationLoop()
{
    if (_scanState == ScanState::Running)
    {
        _joinStart = millis();  // A join would stop the scan: wait, and give the join its full time after it
        return;
    }
    const wl_status_t status = WiFi.status();
    if (status == WL_CONNECTED)
    {
        return;
    }
    const bool failure = (status == WL_NO_SSID_AVAIL || status == WL_CONNECT_FAILED);
    if (!failure)
    {
        _joinProgress = true;
    }
    // WiFi.begin() keeps the old status until the next driver event: a failure counts only after other states.
    const unsigned long elapsed = millis() - _joinStart;
    const bool failed           = failure && _joinProgress && elapsed > _failWait;
    if (_joinSlot >= 0 && !failed && elapsed <= _joinWait)
    {
        return;
    }
    const WifiConfig &settings = wifiSettings.active();
    for (int n = 1; n <= oat::core::wifi::MaxNetworks; ++n)
    {
        const int slot = (_joinSlot + n) % oat::core::wifi::MaxNetworks;  // From slot 0 when _joinSlot is -1
        if (settings.networks[slot].ssid[0] != '\0')
        {
            WiFi.disconnect();
            joinNetwork(slot);
            return;
        }
    }
}

bool WifiControl::startNetworkScan()
{
    if (wifiSettings.active().mode == WIFI_MODE_DISABLED)
    {
        return false;
    }
    if (_scanState == ScanState::Running)
    {
        return true;  // Keep the scan that runs
    }
    _scanModeBefore = WiFi.getMode();
    _scanBegan      = millis();
    if (_scanModeBefore != WIFI_MODE_AP && WiFi.status() != WL_CONNECTED)
    {
        WiFi.disconnect();  // A join in progress stops a scan from starting (ESP_ERR_WIFI_STATE)
    }
    _scanTries = 0;
    _scanList.clear();
    _scanState   = ScanState::Running;
    _scanRetryAt = millis();  // scanLoop() starts the first try
    return true;
}

// Starts one asynchronous scan. On the OAE such scans sometimes do not finish, so scanLoop() stops a failed one and
// tries again, three times in all.
bool WifiControl::beginScan()
{
    ++_scanTries;
    _scanStart   = millis();
    _scanRetryAt = 0;
    WiFi.scanDelete();                                 // Drops a late result of a stopped scan
    if (WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING)  // In AP mode this also turns the station interface on
    {
        return true;
    }
    LOG(DEBUG_WIFI, "[WIFI]: Scan did not start");
    return false;
}

void WifiControl::scanLoop()
{
    if (_scanState != ScanState::Running)
    {
        return;
    }
    if (_scanRetryAt != 0)
    {
        // Waiting before the next try, so that a stopped scan has ended in the driver.
        if (millis() - _scanRetryAt < 500UL)
        {
            return;
        }
        if (beginScan())
        {
            return;
        }
        // Did not start: count it as a failed try.
    }
    else
    {
        // Not WiFi.scanComplete() alone: its fixed 6 s timeout is too short for a scan while connected. Wait for the
        // driver's "done" bit up to 15 s instead.
        if (!(WiFiGenericClass::getStatusBits() & WIFI_SCAN_DONE_BIT) && millis() - _scanStart <= 15000UL)
        {
            return;
        }
    }
    // After the 15 s, scanComplete() also clears the library's "scanning" bit, which would block the next scan.
    const int found = (_scanRetryAt != 0) ? WIFI_SCAN_FAILED : WiFi.scanComplete();
    if (found <= 0)
    {
        // Failed, did not start, or nothing found (also seen when a scan was cut short): try again.
        esp_wifi_scan_stop();  // A timed-out scan may still run in the driver
        if (_scanTries < 3)
        {
            _scanRetryAt = millis();
            return;
        }
        _scanState = (found == 0) ? ScanState::Done : ScanState::Failed;
    }
    else
    {
        for (int i = 0; i < found; ++i)
        {
            _scanList.add(WiFi.SSID(i).c_str(), WiFi.RSSI(i), WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
        }
        _scanState = ScanState::Done;
    }
    _scanRetryAt = 0;
    WiFi.scanDelete();
    LOG(DEBUG_WIFI, "[WIFI]: Scan done: %d networks listed", _scanList.count());
    if (WiFi.getMode() != _scanModeBefore)
    {
        WiFi.mode(_scanModeBefore);  // The scan turned the station interface on in AP mode
    }
    // Joins and the failover waited during the scan: give the failover that time back, and join again at once.
    if (_infraStart != 0)
    {
        _infraStart += millis() - _scanBegan;
    }
    _joinStart = millis() - _joinWait - 1;
}

String WifiControl::getScanState()
{
    switch (_scanState)
    {
        case ScanState::Running:
            return "RUNNING";
        case ScanState::Done:
            return String(_scanList.count());
        case ScanState::Failed:
            return "FAILED";
        case ScanState::None:
            break;
    }
    return "NONE";
}

// "<ssidHex>,<rssi>,<open>"
bool WifiControl::getScanEntry(int index, String &reply)
{
    if (_scanState != ScanState::Done || index < 0 || index >= _scanList.count())
    {
        return false;
    }
    const oat::core::wifi::ScanEntry &entry = _scanList.entry(index);
    char ssidHex[2 * oat::core::wifi::MaxSsidLength + 1];
    oat::core::wifi::encodeHex(entry.ssid, ssidHex, sizeof(ssidHex));
    reply = String(ssidHex) + "," + String(entry.rssi) + "," + (entry.open ? "1" : "0");
    return true;
}

int WifiControl::connectedSlot() const
{
    const int mode = wifiSettings.active().mode;
    if (mode == WIFI_MODE_AP_ONLY || mode == WIFI_MODE_DISABLED || _failedOver || WiFi.status() != WL_CONNECTED)
    {
        return -1;
    }
    return _joinSlot;
}

bool WifiControl::startAccessPointMode()
{
    LOG(DEBUG_WIFI, "[WIFI]: Starting AP Mode Wifi");
    const WifiConfig &settings = wifiSettings.active();
    // Never start an open access point: anyone in range could then read the OTA password and flash firmware.
    if (!oat::core::wifi::isValidAccessPointKey(settings.accessPointKey))
    {
        LOG(DEBUG_WIFI, "[WIFI]: No valid AP key (8-63 characters), AP not started");
        return false;
    }
    IPAddress local_ip(192, 168, 1, 1);
    IPAddress gateway(192, 168, 1, 1);
    IPAddress subnet(255, 255, 255, 0);

    #if defined(ESP32)
    WiFi.setHostname(settings.hostname);
    #endif

    // AP with an idle station interface: a scan (:XSWL#) then needs no mode change. A mode change restarts the AP
    // and drops its clients [board].
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAPConfig(local_ip, gateway, subnet);
    if (!WiFi.softAP(settings.hostname, settings.accessPointKey))
    {
        LOG(DEBUG_WIFI, "[WIFI]: AP mode could not be started!");
        return false;
    }
    #if defined(ESP32) && (WIFI_OTA_ENABLED == 1)
    accessPointStarted = true;
    #endif

    establishServers();
    return true;
}

String wifiStatus(int status)
{
    if (status == WL_IDLE_STATUS)
        return "Idle.";
    if (status == WL_NO_SSID_AVAIL)
        return "No SSID available.";
    if (status == WL_SCAN_COMPLETED)
        return "Scan completed.";
    if (status == WL_CONNECTED)
        return "Connected!";
    if (status == WL_CONNECT_FAILED)
        return "Connect failed.";
    if (status == WL_CONNECTION_LOST)
        return "Connection Lost.";
    if (status == WL_DISCONNECTED)
        return "Disconnected.";
    return "Status " + String(status);
}

String WifiControl::getStatus()
{
    const WifiConfig &settings = wifiSettings.active();
    if (settings.mode == WIFI_MODE_DISABLED)
    {
        return "0,";
    }

    String result = "1,";

    if (settings.mode == WIFI_MODE_INFRASTRUCTURE)
    {
        result += "Infrastructure,";
    }
    else if (settings.mode == WIFI_MODE_AP_ONLY)
    {
        result += "Access Point,";
    }
    else if (settings.mode == WIFI_MODE_ATTEMPT_INFRASTRUCTURE_FAIL_TO_AP)
    {
        result += _failedOver ? "Access Point," : "Infra-Fail-To-AP,";
    }

    // Station-interface fields only apply while we are (still) running as a station
    bool stationMode = (settings.mode != WIFI_MODE_AP_ONLY) && !_failedOver;
    if (stationMode)
    {
        result += wifiStatus(WiFi.status()) + ",";
    }
    #if defined(ESP32)
    result += WiFi.getHostname();
    result += ",";
    #endif

    result += getIP() + ":" + WIFI_PORT + ",";
    if (stationMode)
    {
        // The joined network. An SSID can contain '#' or ',', which would end the reply or add a field.
        const int slot = connectedSlot();
        String ssid    = slot >= 0 ? settings.networks[slot].ssid : "";
        ssid.replace('#', '_');
        ssid.replace(',', '_');
        result += ssid + ",";
    }
    result += String(settings.hostname);

    return result;
}

// :XGWS# "<mode>,<state>,<source>,<hostname>,<ip>,<port>,<connectedSlot>,<apKeySet>", always 8 fields.
String WifiControl::getSettingsReply()
{
    const WifiConfig &settings = wifiSettings.active();
    const int slot             = connectedSlot();
    String state;
    String ip;
    if (settings.mode == WIFI_MODE_DISABLED)
    {
        state = "OFF";
    }
    else if (settings.mode == WIFI_MODE_AP_ONLY || _failedOver)
    {
        state = _failedOver ? "AP_FAILOVER" : "AP";
        ip    = WiFi.softAPIP().toString();
    }
    else if (slot >= 0)
    {
        state = "STA_CONNECTED";
        ip    = WiFi.localIP().toString();
    }
    else
    {
        state = "STA_CONNECTING";
    }
    String result = String(settings.mode) + "," + state + "," + (wifiSettings.fromNvs() ? "NVS" : "BUILD") + ",";
    // A build host name is not checked at compile time: keep '#' and ',' from breaking the fields.
    String hostname = settings.hostname;
    hostname.replace('#', '_');
    hostname.replace(',', '_');
    result += hostname + "," + ip + "," + String(WIFI_PORT) + ",";
    result += (slot >= 0 ? String(slot) : String("")) + ",";
    result += oat::core::wifi::isValidAccessPointKey(settings.accessPointKey) ? "1" : "0";
    return result;
}

void WifiControl::establishServers()
{
    delete _tcpServer;
    _tcpServer = new WiFiServer(WIFI_PORT);
    _tcpServer->begin();
    _tcpServer->setNoDelay(true);

    delete _udp;
    _udp = new WiFiUDP();
    _udp->begin(WIFI_UDP_DISCOVERY_PORT);
}

String WifiControl::getIP()
{
    const int mode = wifiSettings.active().mode;
    if (mode == WIFI_MODE_DISABLED)
    {
        return "NONE";
    }
    if (mode == WIFI_MODE_AP_ONLY || _failedOver)
    {
        return WiFi.softAPIP().toString();
    }
    return WiFi.localIP().toString();
}

void WifiControl::clearCmd()
{
    _currCmd = "";
    _currCmd.reserve(_defaultCapacity);
}

void WifiControl::loop()
{
    wifiSettings.restartIfRequested(_mount->isSlewingRAorDEC() || _mount->isFindingHome());

    const int mode = wifiSettings.active().mode;
    if (mode == WIFI_MODE_DISABLED)
    {
        return;
    }

    #if defined(ESP32) && (WIFI_OTA_ENABLED == 1)
    checkOtaAutoConfirm();
    #endif

    scanLoop();

    // Monitor the station interface until we operate as an access point
    if (mode != WIFI_MODE_AP_ONLY && !_failedOver)
    {
        if (_status != WiFi.status())
        {
            if (_status == WL_CONNECTED)
            {
                _joinStart = millis();  // Connection lost: give the driver time to reconnect by itself
            }
            _status = WiFi.status();
            LOG(DEBUG_WIFI, "[WIFI]: Connected status changed to %s", wifiStatus(_status).c_str());
            if (_status == WL_CONNECTED)
            {
                _infraStart = 0;  // Fail over only at start: after a loss, keep trying the saved networks
                establishServers();
                LOG(DEBUG_WIFI, "[WIFI]: Connected to slot %d at %s:%d", _joinSlot, WiFi.localIP().toString().c_str(), WIFI_PORT);
            }
        }
        stationLoop();
        if (_status != WL_CONNECTED)
        {
            infraToAPFailover();
        }
    }

    if (_tcpServer == nullptr || _udp == nullptr)
    {
        return;
    }

    _mount->loop();

    tcpLoop();
    udpLoop();
}

void WifiControl::infraToAPFailover()
{
    if (_scanState == ScanState::Running)
    {
        return;  // Starting the AP now would stop the scan
    }
    if (_infraStart != 0 && !WiFi.isConnected() && millis() - _infraStart > _infraWait)
    {
        _infraStart = 0;
        // Without a valid AP key there is no access point: keep trying the station instead of going offline.
        if (!oat::core::wifi::isValidAccessPointKey(wifiSettings.active().accessPointKey))
        {
            LOG(DEBUG_WIFI, "[WIFI]: No valid AP key, no failover. Station keeps trying.");
            return;
        }
        WiFi.disconnect();
        if (!startAccessPointMode())
        {
            WiFi.mode(WIFI_STA);  // No access point: the station keeps trying
            return;
        }
        _failedOver = true;
        LOG(DEBUG_WIFI, "[WIFI]: Could not connect to Infra, Starting AP.");
    }
}

void WifiControl::tcpLoop()
{
    if (!_tcpServer)
        return;

    if (!client.connected())
    {
        if (_currCmd.length() != 0)
        {
            clearCmd();
        }
        _discardToTerminator = false;
        client               = _tcpServer->accept();
        if (!client.connected())
            return;
    }

    int avail;
    while ((avail = client.available()) != 0)
    {
        LOG(DEBUG_WIFI, "[WIFITCP]: Available bytes %d. Peeking.", avail);

        // Peek first byte and check for ACK (0x06) handshake
        if (_currCmd.length() == 0)
        {
            int peek = client.peek();
            LOG(DEBUG_WIFI, "[WIFITCP]: First byte is %x", peek);
            if (peek == 0x06)
            {
                client.read();
                LOG(DEBUG_WIFI, "[WIFITCP]: Query <-- Handshake request");
                client.write("P");
                LOG(DEBUG_WIFI, "[WIFITCP]: Reply --> P (polar mode)");
                _mount->loop();
            }
        }

        int recv;
        while ((recv = client.read()) != -1)
        {
            // Prevent newlines from polluting the command string
            if (recv == '\n' || recv == '\r')
            {
                _mount->loop();
                continue;
            }
            // After an overflow, drop the rest of that command: logging or running its tail could expose a key.
            if (_discardToTerminator)
            {
                _discardToTerminator = (recv != '#');
                _mount->loop();
                continue;
            }

            _currCmd += (char) recv;
            if (recv == '#')
            {
                LOG(DEBUG_WIFI,
                    "[WIFITCP]: Query <-- %s",
                    oat::core::wifi::isSecretCommand(_currCmd.c_str()) ? "<Wi-Fi key command>" : _currCmd.c_str());
                const char *retVal = _cmdProcessor->processCommand(_currCmd);

                if (retVal[0] != '\0')
                {
                    client.write(retVal);
                    LOG(DEBUG_WIFI, "[WIFITCP]: Reply --> %s", retVal);
                }
                else
                {
                    LOG(DEBUG_WIFI, "[WIFITCP]: No Reply");
                }
                clearCmd();
            }

            // Prevent memory overconsumption
            if (_currCmd.length() == _maxCapacity)
            {
                LOG(DEBUG_WIFI, "[WIFITCP]: Command string reached maximum capacity --> clear");
                clearCmd();
                _discardToTerminator = true;
            }
            _mount->loop();
        }
    }
}

void WifiControl::udpLoop()
{
    if (!_udp)
        return;

    int packetSize = _udp->parsePacket();
    if (packetSize)
    {
        String lookingFor = "skyfi:";
        String reply      = "skyfi:";
        reply += wifiSettings.active().hostname;
        reply += "@";
        reply += getIP();
        LOG(DEBUG_WIFI,
            "[WIFIUDP]: Received %d bytes from %s, port %d",
            packetSize,
            _udp->remoteIP().toString().c_str(),
            _udp->remotePort());
        char incomingPacket[256];
        int len             = _udp->read(incomingPacket, sizeof(incomingPacket) - 1);
        incomingPacket[len] = 0;
        LOG(DEBUG_WIFI, "[WIFIUDP]: Received: %s", incomingPacket);

        incomingPacket[lookingFor.length()] = 0;
        if (lookingFor.equalsIgnoreCase(incomingPacket))
        {
            _udp->beginPacket(_udp->remoteIP(), WIFI_UDP_DISCOVERY_PORT);
            /*unsigned char bytes[255];
            reply.getBytes(bytes, 255);
            _udp->write(bytes, reply.length());*/

    #if defined(ESP32)
            _udp->print(reply.c_str());
    #endif

            _udp->endPacket();
            LOG(DEBUG_WIFI, "[WIFIUDP]: Replied: %s", reply.c_str());
        }
    }
}
#endif
