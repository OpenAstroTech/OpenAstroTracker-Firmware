#pragma once

#include "../Configuration.hpp"

#if (WIFI_ENABLED == 1)
    #include "core/WifiSettingsRules.hpp"

using WifiConfig = oat::core::wifi::Settings;

// Wi-Fi settings: the build's WIFI_* defines, or the settings saved in NVS (namespace "wifi") as one set.
// :XSW...# commands stage values in RAM; apply() saves the active settings with the staged values and restarts the
// board, because Wi-Fi starts only in setup(). Keys are never returned or logged.
class WifiSettings
{
  public:
    void load();
    const WifiConfig &active() const
    {
        return _active;
    }
    // True when the active settings come from NVS, false for the build defaults.
    bool fromNvs() const
    {
        return _fromNvs;
    }
    oat::core::wifi::Staging &staging()
    {
        return _staging;
    }
    bool apply();
    bool clear();
    // Call from the loop: restarts the board a moment after apply() or clear(), so the reply is sent first,
    // and not while a motor runs. Confirms a trial OTA image first, so that the restart does not roll it back.
    void restartIfRequested(bool mountMoving);

  private:
    void requestRestart();
    WifiConfig _active;
    oat::core::wifi::Staging _staging;
    bool _fromNvs               = false;
    bool _restartRequested      = false;
    bool _eraseDriverSettings   = false;
    unsigned long _restartStart = 0;
};

extern WifiSettings wifiSettings;

#endif
