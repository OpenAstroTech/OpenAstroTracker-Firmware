# OpenAstroTracker-Firmware
Official firmware for the OpenAstroTracker. Other important resources can be found [here](https://wiki.openastrotech.com/en/Links).

## Change log
See the [Changelog](Changelog.md) for details about what versions made what changes.

## Coding guidelines

See `.clang-format` file. A GitHub action is run on every PR to make sure that the code complies with the formatting guidelines.

### Run clang-format locally
* Install `clang-format` version 18. _Note: not all distributions default to version 18_
  * Windows: Installers available from [LLVM Website](https://llvm.org/builds/)
  * Ubuntu: `sudo apt install clang-format-18`
  * ArchLinux: `sudo pacman -S clang`
* Run the formatter: 
  * VSCode Extension: [https://marketplace.visualstudio.com/items?itemName=xaver.clang-format](https://marketplace.visualstudio.com/items?itemName=xaver.clang-format)
  * Shell: `bash -c 'shopt -s nullglob globstar;GLOBIGNORE=./src/libs/TimerInterrupt/*; for i in ./{.,src/**,unit_tests,boards/**}/*.{c,cpp,h,hpp}; do clang-format -i $i; done'`
## Contribution

This is an open source project and everyone is welcome to contribute. We will be following these rules while reviewing your pull request:
- The pull request consists **only** of the **changes related to its particular feature or bugfix**. If there are multiple unrelated changes which should be merged into this repository, you have to create a separate pull request for each of them. 
- The pull request **builds correctly**. If it doesn't, please fix the issues and push them to the source branch. You can use the matrix_build.py script to build all the important configurations locally (works similar to our CI).
- The pull request can only be merged **after** all comments were resolved BY **OAT DEVELOPERS**. Please don't resolve the comments yourself since this can lead to missed issues.
- If the pull request is not maintained by its author in a reasonably prompt manner after a review, the developers can decide to close it without merging since the accumulated merge conflicts and original code changes could lead to massive efforts. You can then still recreate your pull request after applying all the required changes on your fork branch.

## Development

Even if Arduino IDE is supported, we highly recommend using VSCode with [PlatformIO](https://platformio.org/) for development. It allows automatic dependency management, powerful IDE, debugging, automatic build flags definition and more.

### Native unit tests

Run the host-based unit tests with PlatformIO:

```shell
pio test -e native -v
```

This executes the tests under `unit_tests/test_common` without requiring any target hardware.

### ESP32 Wi-Fi OTA updates

Upload `firmware.bin` to `POST http://<board-ip>:3232/ota`. Supports infrastructure and access point modes. HTTP is unencrypted; use a trusted local network.

Requires OTA metadata, two application slots, and a rollback-enabled bootloader/framework (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` and `CONFIG_APP_ROLLBACK_ENABLE`). The standard 4 MB ESP32 layout has two 1.25 MiB slots; each image must fit one slot.

1. Set these options in `Configuration_local.hpp` or the board-specific configuration:

   ```cpp
   #define WIFI_ENABLED 1
   #define WIFI_MODE WIFI_MODE_INFRASTRUCTURE
   #define WIFI_INFRASTRUCTURE_MODE_SSID "your-network"
   #define WIFI_INFRASTRUCTURE_MODE_WPAKEY "your-network-password"
   #define WIFI_OTA_ENABLED 1
   #define WIFI_OTA_PASSWORD "your-ota-password"
   ```

   For access point mode, use `WIFI_MODE_AP_ONLY` and set `WIFI_AP_MODE_WPAKEY` (8-63 characters; open access points are not supported). The board address is `192.168.1.1`.

2. Flash the application, bootloader, and partition table once over USB. Use your board's environment (`esp32` or `oaeboardv1`):

   ```sh
   pio run -e oaeboardv1 -t upload
   ```

   If `:XGOTA#` reports `UNDEFINED`, send `:XSOTA#` to confirm the USB-installed baseline before updating.

3. For subsequent updates, retain the hardware and OTA settings. Park the mount, stop all motors including tracking, and disconnect control clients. The board rejects an upload with 409 while a motor runs. This check cannot block a move that a client starts during the upload, so stop the clients first. Build and upload:

   ```sh
   pio run -e oaeboardv1
   curl --fail-with-body -H 'X-OTA-Password: your-ota-password' \
     -H 'Content-Type: application/octet-stream' -H 'Expect:' \
     --data-binary @.pio/build/oaeboardv1/firmware.bin \
     http://<board-ip>:3232/ota
   ```

   Upload the application `firmware.bin`. After a successful upload, the board reboots into a trial image. `TRACK_ON_BOOT` still applies.

4. The board confirms the trial image automatically after it has run for 60 s with Wi-Fi up and the OTA server running. To confirm it earlier, or to check the state, use the serial or Wi-Fi LX200 connection:

   | Command | Response |
   | --- | --- |
   | `:XGOTA#` | `<slot>,<state>,<ota>#`, e.g. `app1,PENDING_VERIFY,1#`; `<ota>` is `1` if the OTA endpoint runs, otherwise `0`; `UNSUPPORTED#` on unsupported builds. |
   | `:XSOTA#` | `1#` if confirmed or already valid; `0#` on failure. |

   Confirmation changes `PENDING_VERIFY` to `VALID` and persists across power cycles. A reset or power cycle before confirmation (for example a crash in the first 60 s, or no Wi-Fi) rolls back. `:XSWA#` and `:XSWC#` confirm the image before they restart the board. Further uploads are rejected until confirmation.

States: `NEW`, `PENDING_VERIFY`, `VALID`, `INVALID`, `ABORTED`, `UNDEFINED`, `ERROR`. `:XSOTA#` accepts `PENDING_VERIFY` or `UNDEFINED`; the automatic confirmation only confirms `PENDING_VERIFY`, not a USB-installed `UNDEFINED` image.

Failed uploads retain the current firmware. Settings are retained; rollback does not revert settings changed during a trial. USB flashing remains available for recovery. A wrong OTA password is answered after a 1 s delay.

### ESP32 Wi-Fi settings at runtime

The `WIFI_*` values are only defaults. The `:XSW...#` LX200 commands (for example from OATControl) save up to five networks, the mode, the access point key and the host name in flash; the mount tries the saved networks in slot order. `:XSWC#` returns to the build defaults. Stop all motors, including tracking, before `:XSWA#` and `:XSWC#`. Use mode `2` (failover to the access point) so that a new location or a wrong key does not lock you out. Commands and rules: `src/core/meade/MeadeProtocol.hpp`.

### Debugging

#### ATmega2560-based

> :warning: **Debugging is only supported on mega2560 platforms at the moment!**

For this example we will be using the `ramps` environment, but you can use any derived environment as well

> You may need to set `debug_port` in your `platformio.ini`, platformio says it will auto-detect the port but it doesn't seem to be working at the moment

Start a gdb shell debugging the current firmware:
```shell
pio run -e ramps -t clean  # Clean the environment
piodebuggdb -e ramps  # Initialize a debug session.
# This will build the firmware in debug mode, and then initialize a remote gdb session
# You may have visual debug capabilities in your IDE if it has platformio integration as well
```

When using `avr-stub` as a debug interface, it requires 2 things:
1. Serial link 0 must not be used in the firmware
    - As such, all external interfaces using `Serial` are disabled in a debug build (`Serial1`, `Serial2` etc are ok)
2. Exclusive access to an interrupt vector
    - This requires hot-patching the arduino framework (specifically `WInterrupts.c`) to disable the ISR registration. The implementation of this is in `pre_script_patch_debug.py`, which should happen automagically

> Note that while avr-stub is in RAM mode, the firmware will run very slowly and timing-related functions might not work correctly

Debugging is still a bit flakey, so you may need to try multiple times in order to get a solid debugging session.

More information is available in the [avr-stub documentation](https://github.com/jdolinay/avr_debug/tree/master/doc)

### Meade Command Documentation
The Meade commands page on the Wiki is generated by running:
```shell
python .\scripts\MeadeCommandParser.py
```
from the main directory. The page is generated in the scripts folder and needs to be copy pasted into the Wiki manually. Please add the version manually (for now) by pasting something like this:
```
> This documentation is current as of Firmware **V1.13.9**
{.is-warning}
```
