#pragma once

/**
 * @file WifiSettingsRules.hpp
 * @brief Pure rules for the Wi-Fi settings that `:XSW...#` commands set at runtime.
 *
 * Values travel hex-encoded, because an SSID or a key can contain `#`, `:` or spaces.
 */

#include <stddef.h>

namespace oat
{
namespace core
{
namespace wifi
{
constexpr size_t MaxSsidLength     = 32;
constexpr size_t MinKeyLength      = 8;   // WPA2 passphrase
constexpr size_t MaxKeyLength      = 63;  // WPA2 passphrase
constexpr size_t MaxHostnameLength = 32;
constexpr int MaxNetworks          = 5;  // Station network slots 0-4

/** Same numbers as the WIFI_MODE_* constants in Constants.hpp. */
enum class WifiMode : int
{
    Infrastructure                  = 0,
    AccessPointOnly                 = 1,
    InfrastructureFailToAccessPoint = 2,
    Disabled                        = 3,
};

enum class WifiField
{
    StationSsid,
    StationKey,
    AccessPointKey,
    Hostname,
};

/** One station network. An empty SSID marks an empty slot. */
struct Network {
    char ssid[MaxSsidLength + 1];
    char key[MaxKeyLength + 1];  // Empty for an open network
};

struct Settings {
    int mode;
    Network networks[MaxNetworks];
    char accessPointKey[MaxKeyLength + 1];
    char hostname[MaxHostnameLength + 1];
};

size_t maxLength(WifiField field);

/** Copies at most maxLength bytes and adds the NUL; target needs maxLength + 1 bytes. */
void copyText(char *target, const char *value, size_t maxLength);

/**
 * Decodes an even number of hex digits into a NUL-terminated string.
 * Fails on an odd length, a non-hex digit, a NUL byte or a result longer than outSize - 1.
 */
bool decodeHex(const char *hex, char *out, size_t outSize);

/** Writes the bytes of text as upper-case hex. Fails if out is too small. */
bool encodeHex(const char *text, char *out, size_t outSize);

bool isValidMode(int mode);
/** 1-32 bytes. */
bool isValidSsid(const char *ssid);
/** Empty (open network) or 8-63 printable ASCII characters. */
bool isValidStationKey(const char *key);
/** 8-63 printable ASCII characters. An open access point is not allowed. */
bool isValidAccessPointKey(const char *key);
/** 1-32 letters, digits or '-', not starting or ending with '-'. It is also the access point SSID. */
bool isValidHostname(const char *hostname);
/**
 * A host name that the settings can keep: 1-32 printable ASCII characters without ',' or '#'. Wider than
 * isValidHostname, so a build host name such as "OAT_1" does not block saving other settings.
 */
bool isUsableHostname(const char *hostname);
bool isValidValue(WifiField field, const char *value);
bool isValidSlot(int slot);

/**
 * True when the settings can be saved and used: a valid mode, a usable hostname, every slot empty or a valid SSID and key,
 * no SSID in two slots, an AP key empty or valid, at least one network in a station mode, a valid AP key in an AP mode.
 */
bool isValidSettings(const Settings &settings);

constexpr int MaxScanEntries = 20;

/** One network found by a scan (`:XGWLn#`). */
struct ScanEntry {
    char ssid[MaxSsidLength + 1];
    int rssi;
    bool open;
};

/**
 * Scan results for `:XGWLn#`: one entry per SSID (the strongest), hidden (empty) SSIDs left out, sorted by signal,
 * strongest first, at most MaxScanEntries.
 */
class ScanList
{
  public:
    void clear()
    {
        _count = 0;
    }
    void add(const char *ssid, int rssi, bool open);
    int count() const
    {
        return _count;
    }
    const ScanEntry &entry(int index) const
    {
        return _entries[index];
    }

  private:
    ScanEntry _entries[MaxScanEntries];
    int _count = 0;
};

/** True for `:XSWK` and `:XSWP` commands (spaces ignored, as the parser does), whose payload is a key. */
bool isSecretCommand(const char *command);

/**
 * Values staged by `:XSW...#` commands until `:XSWA#`. For one slot the last command wins:
 * a delete drops the staged SSID and key of that slot, a later SSID or key drops the delete.
 */
class Staging
{
  public:
    Staging();
    /** Drops all staged values (`:XSWX#`). */
    void reset();
    bool stageMode(int mode);
    /** AccessPointKey or Hostname. */
    bool stageValue(WifiField field, const char *value);
    /** StationSsid or StationKey of a slot. */
    bool stageNetwork(int slot, WifiField field, const char *value);
    bool stageDelete(int slot);

    /**
     * Writes base with the staged values into out. Fails, and out is not usable, when the result is not valid
     * (isValidSettings) or a slot gets a new SSID without a staged key: a saved key never moves to another network.
     */
    bool merge(const Settings &base, Settings &out) const;

  private:
    Settings _values;
    bool _mode;
    bool _accessPointKey;
    bool _hostname;
    bool _ssid[MaxNetworks];
    bool _key[MaxNetworks];
    bool _delete[MaxNetworks];
};

}  // namespace wifi
}  // namespace core
}  // namespace oat
