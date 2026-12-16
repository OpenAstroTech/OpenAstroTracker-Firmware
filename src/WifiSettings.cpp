#include "../Configuration.hpp"
#include "Utility.hpp"
#include "WifiSettings.hpp"

#if (WIFI_ENABLED == 1)
    #include <Preferences.h>
    #include <esp_ota_ops.h>
    #include <esp_wifi.h>
    #include <string.h>

using oat::core::wifi::WifiMode;
namespace rules = oat::core::wifi;

static_assert(static_cast<int>(WifiMode::Infrastructure) == WIFI_MODE_INFRASTRUCTURE, "WifiMode must match WIFI_MODE_*");
static_assert(static_cast<int>(WifiMode::AccessPointOnly) == WIFI_MODE_AP_ONLY, "WifiMode must match WIFI_MODE_*");
static_assert(static_cast<int>(WifiMode::InfrastructureFailToAccessPoint) == WIFI_MODE_ATTEMPT_INFRASTRUCTURE_FAIL_TO_AP,
              "WifiMode must match WIFI_MODE_*");
static_assert(static_cast<int>(WifiMode::Disabled) == WIFI_MODE_DISABLED, "WifiMode must match WIFI_MODE_*");

// The build defaults must follow the same rules as the :XSW...# commands. sizeof includes the terminating NUL.
static_assert(sizeof(WIFI_INFRASTRUCTURE_MODE_SSID) - 1 <= rules::MaxSsidLength, "WIFI_INFRASTRUCTURE_MODE_SSID: at most 32 characters");
static_assert(sizeof(WIFI_INFRASTRUCTURE_MODE_WPAKEY) == 1
                  || (sizeof(WIFI_INFRASTRUCTURE_MODE_WPAKEY) - 1 >= rules::MinKeyLength
                      && sizeof(WIFI_INFRASTRUCTURE_MODE_WPAKEY) - 1 <= rules::MaxKeyLength),
              "WIFI_INFRASTRUCTURE_MODE_WPAKEY: empty (open network) or 8-63 characters");
static_assert(sizeof(WIFI_HOSTNAME) - 1 <= rules::MaxHostnameLength, "WIFI_HOSTNAME: at most 32 characters");
constexpr bool hasReplyCharacter(const char *text)
{
    return *text != '\0' && (*text == ',' || *text == '#' || hasReplyCharacter(text + 1));
}
static_assert(sizeof(WIFI_HOSTNAME) > 1 && !hasReplyCharacter(WIFI_HOSTNAME), "WIFI_HOSTNAME: 1-32 characters without ',' or '#'");
    #if (WIFI_MODE == WIFI_MODE_AP_ONLY) || (WIFI_MODE == WIFI_MODE_ATTEMPT_INFRASTRUCTURE_FAIL_TO_AP)
static_assert(sizeof(WIFI_AP_MODE_WPAKEY) - 1 >= rules::MinKeyLength && sizeof(WIFI_AP_MODE_WPAKEY) - 1 <= rules::MaxKeyLength,
              "WIFI_AP_MODE_WPAKEY: 8-63 characters; open access points are not supported");
    #endif

WifiSettings wifiSettings;

namespace
{
const char *const preferencesNamespace = "wifi";
const char *const preferencesKey       = "settings";
constexpr uint8_t savedVersion         = 2;    // Change when WifiConfig changes
constexpr unsigned long restartDelayMs = 500;  // Time for the reply to reach the client

// Saved as one NVS blob, because one NVS write is atomic: a failed save never leaves part of the new settings.
struct SavedSettings {
    uint8_t version;
    WifiConfig values;
};

bool readSaved(Preferences &preferences, SavedSettings &saved)
{
    // isKey() first: getBytesLength() logs an error on a missing key, which would land in the LX200 reply on Serial.
    return preferences.isKey(preferencesKey) && preferences.getBytesLength(preferencesKey) == sizeof(saved)
           && preferences.getBytes(preferencesKey, &saved, sizeof(saved)) == sizeof(saved) && saved.version == savedVersion;
}

// The build's WIFI_* defines: its network goes into slot 0.
void setBuildDefaults(WifiConfig &config)
{
    memset(&config, 0, sizeof(config));
    config.mode = WIFI_MODE;
    rules::copyText(config.networks[0].ssid, WIFI_INFRASTRUCTURE_MODE_SSID, rules::MaxSsidLength);
    rules::copyText(config.networks[0].key, WIFI_INFRASTRUCTURE_MODE_WPAKEY, rules::MaxKeyLength);
    // A build in a station mode may have a short AP key; it can never start an AP, so leave it out.
    if (rules::isValidAccessPointKey(WIFI_AP_MODE_WPAKEY))
    {
        rules::copyText(config.accessPointKey, WIFI_AP_MODE_WPAKEY, rules::MaxKeyLength);
    }
    rules::copyText(config.hostname, WIFI_HOSTNAME, rules::MaxHostnameLength);
}
}  // namespace

void WifiSettings::load()
{
    setBuildDefaults(_active);
    _fromNvs = false;

    Preferences preferences;
    SavedSettings saved;
    if (preferences.begin(preferencesNamespace, true))  // Fails when nothing was saved yet
    {
        if (readSaved(preferences, saved) && rules::isValidSettings(saved.values))
        {
            _active  = saved.values;
            _fromNvs = true;
        }
        else
        {
            LOG(DEBUG_WIFI, "[WIFI]: No valid saved settings, using the build defaults");
        }
        preferences.end();
    }
    memset(&saved, 0, sizeof(saved));  // Do not leave keys on the stack
    _staging.reset();
    LOG(DEBUG_WIFI, "[WIFI]: Settings from %s: mode %d, hostname '%s'", _fromNvs ? "NVS" : "build", _active.mode, _active.hostname);
}

bool WifiSettings::apply()
{
    SavedSettings saved;
    memset(&saved, 0, sizeof(saved));
    saved.version = savedVersion;
    // The active settings with the staged values become the saved set.
    if (_restartRequested || !_staging.merge(_active, saved.values))
    {
        memset(&saved, 0, sizeof(saved));  // Do not leave keys on the stack
        return false;
    }

    Preferences preferences;
    bool stored = false;
    if (preferences.begin(preferencesNamespace, false))
    {
        stored = preferences.putBytes(preferencesKey, &saved, sizeof(saved)) == sizeof(saved);
        preferences.end();
    }
    memset(&saved, 0, sizeof(saved));  // Do not leave keys on the stack
    LOG(DEBUG_WIFI, "[WIFI]: Settings %s", stored ? "saved, restarting" : "NOT saved");
    if (stored)
    {
        _staging.reset();
        requestRestart();
    }
    return stored;
}

bool WifiSettings::clear()
{
    if (_restartRequested)
    {
        return false;
    }
    Preferences preferences;
    if (!preferences.begin(preferencesNamespace, false))
    {
        return false;
    }
    const bool cleared = preferences.clear();
    preferences.end();
    LOG(DEBUG_WIFI, "[WIFI]: Settings %s", cleared ? "erased, restarting" : "NOT erased");
    if (cleared)
    {
        _eraseDriverSettings = true;
        requestRestart();
    }
    return cleared;
}

void WifiSettings::requestRestart()
{
    _restartRequested = true;
    _restartStart     = millis();
}

void WifiSettings::restartIfRequested(bool mountMoving)
{
    // A motion started after :XSWA# (tracking too) delays the restart until it stops.
    if (_restartRequested && !mountMoving && millis() - _restartStart >= restartDelayMs)
    {
        Serial.flush();
        if (_eraseDriverSettings)
        {
            // Older builds let the Wi-Fi driver save the SSID and key in its own NVS namespace; erase that copy too.
            // Done here, not in clear(), so the reply to :XSWC# is sent first.
            esp_wifi_restore();
        }
        // A restart rolls back a trial OTA image. This one runs well enough to handle commands, so keep it.
        esp_ota_img_states_t state;
        if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY
            && esp_ota_mark_app_valid_cancel_rollback() != ESP_OK)
        {
            LOG(DEBUG_WIFI, "[WIFI]: OTA image NOT confirmed, the restart rolls it back");
        }
        ESP.restart();
    }
}

#endif
