// Tests for the pure Wi-Fi settings rules (src/core/WifiSettingsRules.cpp).

#include <gtest/gtest.h>

#include "core/WifiSettingsRules.hpp"

#include <stdio.h>
#include <string.h>

namespace wifi = oat::core::wifi;

TEST(WifiSettingsRules, secret_commands_are_key_commands_only)
{
    EXPECT_TRUE(wifi::isSecretCommand(":XSWK6162636465666768#"));
    EXPECT_TRUE(wifi::isSecretCommand(":XSWP6162636465666768"));
    EXPECT_TRUE(wifi::isSecretCommand(": X S W K61"));  // the parser ignores spaces, so must this check
    EXPECT_TRUE(wifi::isSecretCommand(":XSWK"));
    EXPECT_FALSE(wifi::isSecretCommand(":XSWS41#"));
    EXPECT_FALSE(wifi::isSecretCommand(":XSWA#"));
    EXPECT_FALSE(wifi::isSecretCommand(":XSW"));
    EXPECT_FALSE(wifi::isSecretCommand(":XGN#"));
    EXPECT_FALSE(wifi::isSecretCommand("XSWK61"));
    EXPECT_FALSE(wifi::isSecretCommand(""));
    EXPECT_FALSE(wifi::isSecretCommand(nullptr));
}

namespace
{
const char *apKey = "abcdefgh";

wifi::Settings makeSettings(int mode, const char *ssid0, const char *key0, const char *accessPointKey)
{
    wifi::Settings settings {};
    settings.mode = mode;
    strcpy(settings.networks[0].ssid, ssid0);
    strcpy(settings.networks[0].key, key0);
    strcpy(settings.accessPointKey, accessPointKey);
    strcpy(settings.hostname, "OAT");
    return settings;
}
}  // namespace

TEST(WifiSettingsRules, settings_need_what_the_mode_uses)
{
    // Infrastructure (0): a network needed, AP key not
    EXPECT_TRUE(wifi::isValidSettings(makeSettings(0, "Home", "", "")));
    EXPECT_FALSE(wifi::isValidSettings(makeSettings(0, "", "", apKey)));
    // Access point only (1): AP key needed, network not
    EXPECT_TRUE(wifi::isValidSettings(makeSettings(1, "", "", apKey)));
    EXPECT_FALSE(wifi::isValidSettings(makeSettings(1, "Home", "", "")));
    // Fail over (2): both
    EXPECT_TRUE(wifi::isValidSettings(makeSettings(2, "Home", "", apKey)));
    EXPECT_FALSE(wifi::isValidSettings(makeSettings(2, "Home", "", "")));
    EXPECT_FALSE(wifi::isValidSettings(makeSettings(2, "", "", apKey)));
    // Disabled (3): nothing
    EXPECT_TRUE(wifi::isValidSettings(makeSettings(3, "", "", "")));
    // Unknown modes
    EXPECT_FALSE(wifi::isValidSettings(makeSettings(4, "Home", "", apKey)));
    EXPECT_FALSE(wifi::isValidSettings(makeSettings(-1, "Home", "", apKey)));
}

TEST(WifiSettingsRules, settings_refuse_bad_values)
{
    EXPECT_FALSE(wifi::isValidSettings(makeSettings(0, "Home", "short", "")));    // station key of 5 characters
    EXPECT_FALSE(wifi::isValidSettings(makeSettings(0, "Home", "", "abcdefg")));  // AP key of 7 characters
    wifi::Settings keyWithoutNetwork = makeSettings(0, "Home", "", "");
    strcpy(keyWithoutNetwork.networks[2].key, "abcdefgh");
    EXPECT_FALSE(wifi::isValidSettings(keyWithoutNetwork));
    wifi::Settings badHostname = makeSettings(0, "Home", "", "");
    strcpy(badHostname.hostname, "OAT#1");  // would end an LX200 reply
    EXPECT_FALSE(wifi::isValidSettings(badHostname));
    strcpy(badHostname.hostname, "");
    EXPECT_FALSE(wifi::isValidSettings(badHostname));
}

TEST(WifiSettingsRules, settings_refuse_the_same_ssid_in_two_slots)
{
    wifi::Settings settings = makeSettings(0, "Home", "", "");
    strcpy(settings.networks[4].ssid, "Home");
    EXPECT_FALSE(wifi::isValidSettings(settings));
    strcpy(settings.networks[4].ssid, "home");  // compared byte for byte
    EXPECT_TRUE(wifi::isValidSettings(settings));
}

TEST(WifiSettingsRules, staging_nothing_keeps_the_base)
{
    const wifi::Settings base = makeSettings(2, "Home", "homekey1", apKey);
    wifi::Staging staging;
    wifi::Settings out;
    ASSERT_TRUE(staging.merge(base, out));
    EXPECT_EQ(2, out.mode);
    EXPECT_STREQ("Home", out.networks[0].ssid);
    EXPECT_STREQ("homekey1", out.networks[0].key);
    EXPECT_STREQ(apKey, out.accessPointKey);
}

TEST(WifiSettingsRules, staging_adds_a_network_to_a_free_slot)
{
    const wifi::Settings base = makeSettings(0, "Home", "homekey1", "");
    wifi::Staging staging;
    ASSERT_TRUE(staging.stageNetwork(3, wifi::WifiField::StationSsid, "Field"));
    ASSERT_TRUE(staging.stageNetwork(3, wifi::WifiField::StationKey, "fieldkey"));
    wifi::Settings out;
    ASSERT_TRUE(staging.merge(base, out));
    EXPECT_STREQ("Home", out.networks[0].ssid);
    EXPECT_STREQ("homekey1", out.networks[0].key);
    EXPECT_STREQ("Field", out.networks[3].ssid);
    EXPECT_STREQ("fieldkey", out.networks[3].key);
}

TEST(WifiSettingsRules, staging_a_new_ssid_without_a_key_is_refused)
{
    const wifi::Settings base = makeSettings(0, "Home", "homekey1", "");
    wifi::Staging staging;
    ASSERT_TRUE(staging.stageNetwork(0, wifi::WifiField::StationSsid, "Other"));
    wifi::Settings out;
    // The key of "Home" must not move to "Other".
    EXPECT_FALSE(staging.merge(base, out));
    // An empty key: an open network on purpose.
    ASSERT_TRUE(staging.stageNetwork(0, wifi::WifiField::StationKey, ""));
    ASSERT_TRUE(staging.merge(base, out));
    EXPECT_STREQ("Other", out.networks[0].ssid);
    EXPECT_STREQ("", out.networks[0].key);
}

TEST(WifiSettingsRules, staging_the_same_ssid_keeps_the_saved_key)
{
    const wifi::Settings base = makeSettings(0, "Home", "homekey1", "");
    wifi::Staging staging;
    ASSERT_TRUE(staging.stageNetwork(0, wifi::WifiField::StationSsid, "Home"));
    wifi::Settings out;
    ASSERT_TRUE(staging.merge(base, out));
    EXPECT_STREQ("homekey1", out.networks[0].key);
}

TEST(WifiSettingsRules, staging_only_a_key_keeps_the_ssid)
{
    const wifi::Settings base = makeSettings(0, "Home", "homekey1", "");
    wifi::Staging staging;
    ASSERT_TRUE(staging.stageNetwork(0, wifi::WifiField::StationKey, "newkey12"));
    wifi::Settings out;
    ASSERT_TRUE(staging.merge(base, out));
    EXPECT_STREQ("Home", out.networks[0].ssid);
    EXPECT_STREQ("newkey12", out.networks[0].key);
}

TEST(WifiSettingsRules, staging_a_key_for_an_empty_slot_is_refused)
{
    const wifi::Settings base = makeSettings(0, "Home", "", "");
    wifi::Staging staging;
    ASSERT_TRUE(staging.stageNetwork(1, wifi::WifiField::StationKey, "lonelykey"));
    wifi::Settings out;
    EXPECT_FALSE(staging.merge(base, out));
}

TEST(WifiSettingsRules, staging_delete_and_set_last_command_wins)
{
    const wifi::Settings base = makeSettings(0, "Home", "homekey1", "");
    wifi::Settings out;

    wifi::Staging deleteLast;
    ASSERT_TRUE(deleteLast.stageNetwork(1, wifi::WifiField::StationSsid, "Field"));
    ASSERT_TRUE(deleteLast.stageNetwork(1, wifi::WifiField::StationKey, ""));
    ASSERT_TRUE(deleteLast.stageDelete(1));
    ASSERT_TRUE(deleteLast.merge(base, out));
    EXPECT_STREQ("", out.networks[1].ssid);

    wifi::Staging setLast;
    ASSERT_TRUE(setLast.stageDelete(0));
    ASSERT_TRUE(setLast.stageNetwork(0, wifi::WifiField::StationSsid, "Home"));
    ASSERT_TRUE(setLast.merge(base, out));  // delete dropped: "Home" keeps its saved key
    EXPECT_STREQ("Home", out.networks[0].ssid);
    EXPECT_STREQ("homekey1", out.networks[0].key);
}

TEST(WifiSettingsRules, staging_delete_of_the_last_network_needs_a_mode_without_station)
{
    const wifi::Settings base = makeSettings(2, "Home", "", apKey);
    wifi::Staging staging;
    ASSERT_TRUE(staging.stageDelete(0));
    wifi::Settings out;
    EXPECT_FALSE(staging.merge(base, out));
    ASSERT_TRUE(staging.stageMode(1));
    ASSERT_TRUE(staging.merge(base, out));
    EXPECT_STREQ("", out.networks[0].ssid);
}

TEST(WifiSettingsRules, staging_a_duplicate_ssid_is_refused)
{
    const wifi::Settings base = makeSettings(0, "Home", "", "");
    wifi::Staging staging;
    ASSERT_TRUE(staging.stageNetwork(2, wifi::WifiField::StationSsid, "Home"));
    ASSERT_TRUE(staging.stageNetwork(2, wifi::WifiField::StationKey, ""));
    wifi::Settings out;
    EXPECT_FALSE(staging.merge(base, out));
}

TEST(WifiSettingsRules, staging_reset_drops_everything)
{
    const wifi::Settings base = makeSettings(0, "Home", "", "");
    wifi::Staging staging;
    ASSERT_TRUE(staging.stageMode(3));
    ASSERT_TRUE(staging.stageDelete(0));
    staging.reset();
    wifi::Settings out;
    ASSERT_TRUE(staging.merge(base, out));
    EXPECT_EQ(0, out.mode);
    EXPECT_STREQ("Home", out.networks[0].ssid);
}

TEST(WifiSettingsRules, staging_refuses_bad_slots_and_fields)
{
    wifi::Staging staging;
    EXPECT_FALSE(staging.stageNetwork(5, wifi::WifiField::StationSsid, "Home"));
    EXPECT_FALSE(staging.stageNetwork(-1, wifi::WifiField::StationSsid, "Home"));
    EXPECT_FALSE(staging.stageNetwork(0, wifi::WifiField::Hostname, "OAT"));
    EXPECT_FALSE(staging.stageValue(wifi::WifiField::StationSsid, "Home"));
    EXPECT_FALSE(staging.stageDelete(5));
    EXPECT_FALSE(staging.stageMode(4));
}

TEST(WifiSettingsRules, encode_hex_writes_upper_case_bytes)
{
    char out[9];
    EXPECT_TRUE(wifi::encodeHex("My#,", out, sizeof(out)));
    EXPECT_STREQ("4D79232C", out);
    EXPECT_FALSE(wifi::encodeHex("My#,x", out, sizeof(out)));
    EXPECT_TRUE(wifi::encodeHex("", out, sizeof(out)));
    EXPECT_STREQ("", out);
}

TEST(WifiSettingsRules, keys_must_be_printable_ascii)
{
    EXPECT_TRUE(wifi::isValidAccessPointKey("abc def~!"));
    EXPECT_FALSE(wifi::isValidAccessPointKey("abcdefg\t"));
    EXPECT_FALSE(wifi::isValidAccessPointKey("abcdefg\xC3\xA4"));  // UTF-8 umlaut
    EXPECT_TRUE(wifi::isValidStationKey(""));
    EXPECT_FALSE(wifi::isValidAccessPointKey(""));
}

TEST(WifiSettingsRules, decode_hex_respects_the_output_size)
{
    char out[4];
    EXPECT_TRUE(wifi::decodeHex("414243", out, sizeof(out)));
    EXPECT_STREQ("ABC", out);
    EXPECT_FALSE(wifi::decodeHex("41424344", out, sizeof(out)));
    EXPECT_TRUE(wifi::decodeHex("", out, sizeof(out)));
    EXPECT_STREQ("", out);
}

TEST(WifiSettingsRules, build_hostname_with_underscore_does_not_block_saving)
{
    // A build host name like "OAT_1" fails the :XSWH# rule, but other settings can still be saved.
    wifi::Settings base = makeSettings(0, "Home", "", "");
    strcpy(base.hostname, "OAT_1");
    EXPECT_FALSE(wifi::isValidHostname(base.hostname));
    wifi::Staging staging;
    ASSERT_TRUE(staging.stageNetwork(1, wifi::WifiField::StationSsid, "Field"));
    ASSERT_TRUE(staging.stageNetwork(1, wifi::WifiField::StationKey, ""));
    wifi::Settings out;
    EXPECT_TRUE(staging.merge(base, out));
    EXPECT_STREQ("OAT_1", out.hostname);
}

TEST(WifiSettingsRules, scan_list_keeps_the_strongest_per_ssid_sorted)
{
    wifi::ScanList list;
    list.add("Home", -70, false);
    list.add("Field", -50, true);
    list.add("Home", -40, false);  // a stronger access point of "Home"
    list.add("Home", -80, false);  // a weaker one
    list.add("", -30, true);       // hidden: left out
    ASSERT_EQ(2, list.count());
    EXPECT_STREQ("Home", list.entry(0).ssid);
    EXPECT_EQ(-40, list.entry(0).rssi);
    EXPECT_FALSE(list.entry(0).open);
    EXPECT_STREQ("Field", list.entry(1).ssid);
    EXPECT_EQ(-50, list.entry(1).rssi);
    EXPECT_TRUE(list.entry(1).open);
}

TEST(WifiSettingsRules, scan_list_keeps_the_20_strongest)
{
    wifi::ScanList list;
    char ssid[8];
    for (int i = 0; i < 25; ++i)
    {
        snprintf(ssid, sizeof(ssid), "N%02d", i);
        list.add(ssid, -90 + i, false);  // N24 is the strongest (-66)
    }
    ASSERT_EQ(wifi::MaxScanEntries, list.count());
    EXPECT_STREQ("N24", list.entry(0).ssid);
    EXPECT_EQ(-66, list.entry(0).rssi);
    EXPECT_STREQ("N05", list.entry(19).ssid);  // N00-N04 (the weakest) are dropped
    for (int i = 1; i < list.count(); ++i)
    {
        EXPECT_GE(list.entry(i - 1).rssi, list.entry(i).rssi);
    }
    list.clear();
    EXPECT_EQ(0, list.count());
}
