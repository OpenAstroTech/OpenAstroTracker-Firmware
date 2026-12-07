#include "../Configuration.hpp"
#include "Utility.hpp"
#include "WifiControl.hpp"
#include "MeadeCommandProcessor.hpp"
#include "Mount.hpp"

#if (WIFI_ENABLED == 1)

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
    LOG(DEBUG_WIFI, "[WIFI]: Starting up Wifi As Mode %d\n", WIFI_MODE);

    _cmdProcessor = MeadeCommandProcessor::instance();

    switch (WIFI_MODE)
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
            break;
        case WIFI_MODE_DISABLED:  // Disabled
            WiFi.mode(WIFI_OFF);
            btStop();
            break;
    }

    #if defined(ESP32) && (WIFI_OTA_ENABLED == 1)
    startWifiOta(_mount);
    #endif
}

void WifiControl::startInfrastructureMode()
{
    LOG(DEBUG_WIFI, "[WIFI]: Starting Infrastructure Mode Wifi");
    LOG(DEBUG_WIFI, "[WIFI]:    with host name: %s", String(WIFI_HOSTNAME).c_str());
    LOG(DEBUG_WIFI, "[WIFI]:          for SSID: %s", String(WIFI_INFRASTRUCTURE_MODE_SSID).c_str());
    LOG(DEBUG_WIFI, "[WIFI]:       and WPA key: %s", String(WIFI_INFRASTRUCTURE_MODE_WPAKEY).c_str());

    #if defined(ESP32)
    WiFi.setHostname(WIFI_HOSTNAME);
    #endif
    WiFi.begin(WIFI_INFRASTRUCTURE_MODE_SSID, WIFI_INFRASTRUCTURE_MODE_WPAKEY);
}

bool WifiControl::startAccessPointMode()
{
    LOG(DEBUG_WIFI, "[WIFI]: Starting AP Mode Wifi");
    IPAddress local_ip(192, 168, 1, 1);
    IPAddress gateway(192, 168, 1, 1);
    IPAddress subnet(255, 255, 255, 0);

    #if defined(ESP32)
    WiFi.setHostname(WIFI_HOSTNAME);
    #endif

    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(local_ip, gateway, subnet);
    if (!WiFi.softAP(WIFI_HOSTNAME, WIFI_AP_MODE_WPAKEY))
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
    if (WIFI_MODE == WIFI_MODE_DISABLED)
    {
        return "0,";
    }

    String result = "1,";

    if (WIFI_MODE == WIFI_MODE_INFRASTRUCTURE)
    {
        result += "Infrastructure,";
    }
    else if (WIFI_MODE == WIFI_MODE_AP_ONLY)
    {
        result += "Access Point,";
    }
    else if (WIFI_MODE == WIFI_MODE_ATTEMPT_INFRASTRUCTURE_FAIL_TO_AP)
    {
        result += _failedOver ? "Access Point," : "Infra-Fail-To-AP,";
    }

    // Station-interface fields only apply while we are (still) running as a station
    bool stationMode = (WIFI_MODE != WIFI_MODE_AP_ONLY) && !_failedOver;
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
        result += String(WIFI_INFRASTRUCTURE_MODE_SSID) + ",";
    }
    result += String(WIFI_HOSTNAME);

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
    if (WIFI_MODE == WIFI_MODE_DISABLED)
    {
        return "NONE";
    }
    if (WIFI_MODE == WIFI_MODE_AP_ONLY || _failedOver)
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
    if (WIFI_MODE == WIFI_MODE_DISABLED)
    {
        return;
    }

    #if defined(ESP32) && (WIFI_OTA_ENABLED == 1)
    checkOtaAutoConfirm();
    #endif

    // Monitor the station interface until we operate as an access point
    if (WIFI_MODE != WIFI_MODE_AP_ONLY && !_failedOver)
    {
        if (_status != WiFi.status())
        {
            _status = WiFi.status();
            LOG(DEBUG_WIFI, "[WIFI]: Connected status changed to %s", wifiStatus(_status).c_str());
            if (_status == WL_CONNECTED)
            {
                establishServers();
                LOG(DEBUG_WIFI,
                    "[WIFI]: Connecting to SSID %s at %s:%d",
                    WIFI_INFRASTRUCTURE_MODE_SSID,
                    WiFi.localIP().toString().c_str(),
                    WIFI_PORT);
            }
        }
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
    if (_infraStart != 0 && !WiFi.isConnected() && millis() - _infraStart > _infraWait)
    {
        WiFi.disconnect();
        _infraStart = 0;
        if (startAccessPointMode())
        {
            _failedOver = true;

            LOG(DEBUG_WIFI, "[WIFI]: Could not connect to Infra, Starting AP.");
        }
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
        client = _tcpServer->accept();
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

            _currCmd += (char) recv;
            if (recv == '#')
            {
                LOG(DEBUG_WIFI, "[WIFITCP]: Query <-- %s", _currCmd.c_str());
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
        reply += WIFI_HOSTNAME;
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
