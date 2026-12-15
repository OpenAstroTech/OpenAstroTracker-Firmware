#include "WifiSettingsRules.hpp"

#include <string.h>

namespace oat
{
namespace core
{
namespace wifi
{
namespace
{
int hexDigit(char c)
{
    if (c >= '0' && c <= '9')
    {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f')
    {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F')
    {
        return c - 'A' + 10;
    }
    return -1;
}

bool isPrintableAscii(const char *text)
{
    for (; *text != '\0'; ++text)
    {
        if (*text < ' ' || *text > '~')
        {
            return false;
        }
    }
    return true;
}

bool isPassphrase(const char *key)
{
    const size_t length = strlen(key);
    return length >= MinKeyLength && length <= MaxKeyLength && isPrintableAscii(key);
}

void copyText(char *target, const char *value, size_t maxLength)
{
    strncpy(target, value, maxLength);
    target[maxLength] = '\0';
}

bool usesStation(int mode)
{
    return mode == static_cast<int>(WifiMode::Infrastructure) || mode == static_cast<int>(WifiMode::InfrastructureFailToAccessPoint);
}

bool usesAccessPoint(int mode)
{
    return mode == static_cast<int>(WifiMode::AccessPointOnly) || mode == static_cast<int>(WifiMode::InfrastructureFailToAccessPoint);
}

}  // namespace

size_t maxLength(WifiField field)
{
    switch (field)
    {
        case WifiField::StationSsid:
            return MaxSsidLength;
        case WifiField::StationKey:
        case WifiField::AccessPointKey:
            return MaxKeyLength;
        case WifiField::Hostname:
            return MaxHostnameLength;
    }
    return 0;
}

bool decodeHex(const char *hex, char *out, size_t outSize)
{
    if (hex == nullptr || out == nullptr || outSize == 0)
    {
        return false;
    }
    const size_t digits = strlen(hex);
    if (digits % 2 != 0 || digits / 2 > outSize - 1)
    {
        return false;
    }
    for (size_t i = 0; i < digits / 2; ++i)
    {
        const int high = hexDigit(hex[2 * i]);
        const int low  = hexDigit(hex[2 * i + 1]);
        if (high < 0 || low < 0 || (high == 0 && low == 0))
        {
            return false;
        }
        out[i] = static_cast<char>(high * 16 + low);
    }
    out[digits / 2] = '\0';
    return true;
}

bool isValidMode(int mode)
{
    return mode >= static_cast<int>(WifiMode::Infrastructure) && mode <= static_cast<int>(WifiMode::Disabled);
}

bool isValidSsid(const char *ssid)
{
    const size_t length = strlen(ssid);
    return length >= 1 && length <= MaxSsidLength;
}

bool isValidStationKey(const char *key)
{
    return key[0] == '\0' || isPassphrase(key);
}

bool isValidAccessPointKey(const char *key)
{
    return isPassphrase(key);
}

bool isValidHostname(const char *hostname)
{
    const size_t length = strlen(hostname);
    if (length < 1 || length > MaxHostnameLength || hostname[0] == '-' || hostname[length - 1] == '-')
    {
        return false;
    }
    for (size_t i = 0; i < length; ++i)
    {
        const char c = hostname[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'))
        {
            return false;
        }
    }
    return true;
}

void ScanList::add(const char *ssid, int rssi, bool open)
{
    if (ssid == nullptr || !isValidSsid(ssid))
    {
        return;  // Hidden network
    }
    int index = -1;
    for (int i = 0; i < _count; ++i)
    {
        if (strcmp(_entries[i].ssid, ssid) == 0)
        {
            if (rssi <= _entries[i].rssi)
            {
                return;  // A weaker access point of a network already listed
            }
            index = i;
        }
    }
    if (index < 0)
    {
        if (_count < MaxScanEntries)
        {
            index = _count++;
        }
        else if (rssi > _entries[_count - 1].rssi)
        {
            index = _count - 1;  // Replaces the weakest
        }
        else
        {
            return;
        }
    }
    copyText(_entries[index].ssid, ssid, MaxSsidLength);
    _entries[index].rssi = rssi;
    _entries[index].open = open;
    // Move the changed entry to its place: strongest first.
    while (index > 0 && _entries[index].rssi > _entries[index - 1].rssi)
    {
        const ScanEntry swap = _entries[index - 1];
        _entries[index - 1]  = _entries[index];
        _entries[index]      = swap;
        --index;
    }
}

bool isUsableHostname(const char *hostname)
{
    const size_t length = strlen(hostname);
    return length >= 1 && length <= MaxHostnameLength && isPrintableAscii(hostname) && strchr(hostname, ',') == nullptr
           && strchr(hostname, '#') == nullptr;
}

bool isValidValue(WifiField field, const char *value)
{
    switch (field)
    {
        case WifiField::StationSsid:
            return isValidSsid(value);
        case WifiField::StationKey:
            return isValidStationKey(value);
        case WifiField::AccessPointKey:
            return isValidAccessPointKey(value);
        case WifiField::Hostname:
            return isValidHostname(value);
    }
    return false;
}

bool isValidSlot(int slot)
{
    return slot >= 0 && slot < MaxNetworks;
}

bool encodeHex(const char *text, char *out, size_t outSize)
{
    static const char digits[] = "0123456789ABCDEF";
    const size_t length        = strlen(text);
    if (outSize < 2 * length + 1)
    {
        return false;
    }
    for (size_t i = 0; i < length; ++i)
    {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        out[2 * i]            = digits[c >> 4];
        out[2 * i + 1]        = digits[c & 0x0F];
    }
    out[2 * length] = '\0';
    return true;
}

bool isValidSettings(const Settings &settings)
{
    if (!isValidMode(settings.mode) || !isUsableHostname(settings.hostname))
    {
        return false;
    }
    if (settings.accessPointKey[0] != '\0' && !isValidAccessPointKey(settings.accessPointKey))
    {
        return false;
    }
    bool hasNetwork = false;
    for (int i = 0; i < MaxNetworks; ++i)
    {
        const Network &network = settings.networks[i];
        if (network.ssid[0] == '\0')
        {
            if (network.key[0] != '\0')
            {
                return false;  // A key without a network
            }
            continue;
        }
        if (!isValidSsid(network.ssid) || !isValidStationKey(network.key))
        {
            return false;
        }
        for (int j = 0; j < i; ++j)
        {
            if (strcmp(settings.networks[j].ssid, network.ssid) == 0)
            {
                return false;  // The same SSID in two slots
            }
        }
        hasNetwork = true;
    }
    if (usesStation(settings.mode) && !hasNetwork)
    {
        return false;
    }
    if (usesAccessPoint(settings.mode) && !isValidAccessPointKey(settings.accessPointKey))
    {
        return false;
    }
    return true;
}

Staging::Staging()
{
    reset();
}

void Staging::reset()
{
    memset(&_values, 0, sizeof(_values));  // Also removes staged keys from RAM
    _mode           = false;
    _accessPointKey = false;
    _hostname       = false;
    for (int i = 0; i < MaxNetworks; ++i)
    {
        _ssid[i]   = false;
        _key[i]    = false;
        _delete[i] = false;
    }
}

bool Staging::stageMode(int mode)
{
    if (!isValidMode(mode))
    {
        return false;
    }
    _values.mode = mode;
    _mode        = true;
    return true;
}

bool Staging::stageValue(WifiField field, const char *value)
{
    if ((field != WifiField::AccessPointKey && field != WifiField::Hostname) || !isValidValue(field, value))
    {
        return false;
    }
    if (field == WifiField::AccessPointKey)
    {
        copyText(_values.accessPointKey, value, MaxKeyLength);
        _accessPointKey = true;
    }
    else
    {
        copyText(_values.hostname, value, MaxHostnameLength);
        _hostname = true;
    }
    return true;
}

bool Staging::stageNetwork(int slot, WifiField field, const char *value)
{
    if (!isValidSlot(slot) || (field != WifiField::StationSsid && field != WifiField::StationKey) || !isValidValue(field, value))
    {
        return false;
    }
    Network &network = _values.networks[slot];
    if (field == WifiField::StationSsid)
    {
        copyText(network.ssid, value, MaxSsidLength);
        _ssid[slot] = true;
    }
    else
    {
        copyText(network.key, value, MaxKeyLength);
        _key[slot] = true;
    }
    _delete[slot] = false;
    return true;
}

bool Staging::stageDelete(int slot)
{
    if (!isValidSlot(slot))
    {
        return false;
    }
    memset(&_values.networks[slot], 0, sizeof(Network));
    _ssid[slot]   = false;
    _key[slot]    = false;
    _delete[slot] = true;
    return true;
}

bool Staging::merge(const Settings &base, Settings &out) const
{
    out = base;
    if (_mode)
    {
        out.mode = _values.mode;
    }
    if (_accessPointKey)
    {
        memcpy(out.accessPointKey, _values.accessPointKey, sizeof(out.accessPointKey));
    }
    if (_hostname)
    {
        memcpy(out.hostname, _values.hostname, sizeof(out.hostname));
    }
    for (int i = 0; i < MaxNetworks; ++i)
    {
        Network &network = out.networks[i];
        if (_delete[i])
        {
            memset(&network, 0, sizeof(Network));
            continue;
        }
        if (_ssid[i])
        {
            if (!_key[i] && strcmp(network.ssid, _values.networks[i].ssid) != 0)
            {
                return false;  // A new network needs its own key (or an empty key for an open network)
            }
            memcpy(network.ssid, _values.networks[i].ssid, sizeof(network.ssid));
        }
        if (_key[i])
        {
            memcpy(network.key, _values.networks[i].key, sizeof(network.key));
        }
    }
    return isValidSettings(out);
}

bool isSecretCommand(const char *command)
{
    if (command == nullptr)
    {
        return false;
    }
    const char *prefix = ":XSW";
    for (; *prefix != '\0'; ++command)
    {
        if (*command == '\0')
        {
            return false;
        }
        if (*command == ' ')
        {
            continue;
        }
        if (*command != *prefix)
        {
            return false;
        }
        ++prefix;
    }
    while (*command == ' ')
    {
        ++command;
    }
    return *command == 'K' || *command == 'P';
}

}  // namespace wifi
}  // namespace core
}  // namespace oat
