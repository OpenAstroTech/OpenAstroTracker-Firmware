# Architecture

Goal architecture for OpenAstroTracker-Firmware: a hardware-independent domain core behind
explicit ports, adapters that bind those ports to the Arduino/HAL layer, and one composition
root per board.

See [PLAN.md](PLAN.md) for the migration plan.

---

## 1. Overview

The firmware drives an equatorial mount over a Meade LX200 serial protocol and runs on several
boards with different stepper drivers, displays and accessories.

The design separates four concerns:

| Concern | Owner |
|---------|-------|
| What the mount should do | `core/` — pure domain logic |
| What the domain needs from outside itself | `ports/` — domain interfaces |
| What the hardware can do | `hal/` — hardware capabilities and platform backends |
| Which combination runs on this board | `app/` — composition root |

Adapters sit between the middle two: each adapter implements a port using one or more HAL
services, and nothing else.

The resulting call graph is identical on every board. Board differences appear only as different
objects constructed in the composition root, never as different code paths in the domain.

---

## 2. Design principles

1. **The dependency rule is absolute.** `core/` may depend only on `types/` and `ports/`.
   `adapters/` may depend on `types/`, `ports/`, and `hal/`. `hal/` may depend on hardware
   libraries. `app/` may depend on everything. `types/` depends on nothing. Nothing points outward
   from an inner layer.

2. **The domain is hardware-free.** `core/` never includes `<Arduino.h>`, never uses `String`,
   `Serial`, `millis()`, `LOG()`, or a board pin header. It uses standard C++ only: there is no
   `etl::` container in the domain, and no STL container anywhere in the firmware. (`-D ETL_NO_STL`
   is still set for the AVR builds, because the vendored interrupt-stepper engine's headers use
   `etl::delegate` and are compiled from our own translation units.)

3. **Ports describe needs, HAL describes capabilities.** A port answers "what does the domain
   want" (`IStepperAxis::moveTo`, `IClock::now`). A HAL interface answers "what can this platform
   do" (`IStepperMotor::moveTo`, `ISerialPort::read`). An adapter composes HAL services to satisfy a
   port, so a new stepper library needs a new HAL backend and a new domain requirement needs a
   port, never the other way round.

   A HAL backend may wrap a platform library rather than a bare chip register: `IStepperMotor` is
   the motion-engine surface (`moveTo`, `setSpeed`, `run`/`runSpeed`, `currentPosition`,
   `distanceToGo`, `isRunning`, `setPinsInverted`, …), implemented by `AccelStepper` on
   ESP32/RP2040 and by the vendored `InterruptStepper` on AVR. Library names therefore appear only
   under `hal/`, never in `ports/` or `core/`.

4. **Configuration is read exactly once, in the composition root.** `Configuration*.hpp` macros are
   consumed by a `MountConfig` builder in `app/`; every layer below receives runtime objects.

5. **Runtime polymorphism replaces compile-time feature flags.** Optional axes (AZ, ALT, Focus) are
   either constructed or replaced by a null-object controller. Driver variants are selected as an
   `IMotorDriver` implementation at composition time. Feature `#ifdef`s therefore collapse into a
   single tested call graph instead of 2^N build variants.

6. **Testability is a design constraint.** If a decision cannot be exercised on the host, it belongs
   in an adapter, and the decision itself belongs in `core/`. The domain core is tested with faked
   ports; the target is ≥ 85% line coverage of `core/` with behavioural tests.

7. **Step generation is a backend detail; ISR boundaries are explicit where they exist, and the lock lives in `hal/`.** Whether
   steps come from an MCU timer (AVR), a FreeRTOS task (ESP32), a polled engine (RP2040) or the
   driver itself (a TMC2209 in `VACTUAL` mode pulses nothing) is decided entirely inside `hal/`
   and never influences the core's structure. Where a backend *does* step from interrupt context,
   `IStepperAxis` separates the ISR-safe read (`snapshot()`) from main-loop-only mutation, so no
   controller can hide a cross-context call.

8. **The wire protocol is the only immovable contract.** Meade LX200 behaviour is frozen
   byte-for-byte so Stellarium and ASCOM keep working. Internal C++ APIs may change freely.

9. **Respect the AVR budget.** 256 KB flash and 8 KB SRAM on the ATmega2560: keep the vtable count
   small, mark adapters `final`, and allow static dispatch for hot paths if flash pressure demands
   it.

10. **Coordination is explicit and has one owner.** Controllers are peers only in the type system:
    none calls another's mutating methods. They read `MountState`, publish facts on `EventBus`, and
    ask `MountCoordinator` for anything that changes another controller's behaviour. No handler
    blocks waiting for an action to finish.

11. **Nothing is allocated after boot.** No `new`, no `delete`, no STL or `etl::` container: the
    object graph is built into static storage by the composition root and lives as long as the
    firmware does, so the heap has nothing to fragment and the memory cost is the same number every
    build reports.

12. **One namespace for the firmware.** Every layer namespace sits inside `oat::` — `oat::core`,
    `oat::ports`, `oat::adapters` (and `oat::adapters::meade`), `oat::hal`, `oat::app`, `oat::types`.
    No layer namespace is declared at the global scope, so a name in the firmware can never collide
    with a library's, and `oat::` says at a call site that the symbol is ours.

---

## 3. Layers

| Layer | Directory | May depend on | Contains | Test strategy |
|-------|-----------|---------------|----------|---------------|
| **Types** | `lib/oat-types/src/types/` | nothing but the standard headers | Dependency-free value vocabulary shared by every layer: `DayTime`, `RightAscension`, `Declination`, `Latitude`, `Longitude`, `MathUtil` (`clamp`, `adjustWrap`, `adjustClamp`, `arraySize`), `Button`, `FocuserDirection`, `MountEvent` (with `MountEventType`) | Host unit tests, no fakes needed. |
| **Core** | `lib/oat-core/src/core/` | `oat-types` + `oat-ports` | Controllers (`SlewController`, `TrackingController`, `GuidingController`, `HomingController`, `ParkingController`, `FocusController`, `AzAltController`), algorithms (`SiderealClock`, `CoordinateMath`, `CalendarMath`, `CoordinateFormatter`, `RaTrackingLimit`, `SlewProgressReport`), `SiteTimeService` (the site/time write protocol over `core::SiteTime`), `MountState`, `MountCoordinator`, `EventBus`, `MountConfig` | Host unit tests with faked ports in the `native` PIO env. No hardware, no Arduino. |
| **Ports** | `lib/oat-ports/src/ports/` | the dependency-free vocabulary in `oat-types`, nothing else | `IClock`, `IScheduler`, `ILogger` (+ `LogFormat`), `IPersistentStore`, `IMountSettings`, `IStepperAxis` (+ `AxisSnapshot`), `IMotorDriver`, `IHomingSensor`, `IEndSwitch`, `IDisplay`, `IInfoDisplay` (+ `InfoDisplayState`), `ITransport`, `IGps`, `IGyro`, `IMountMotion`, `IMountConfiguration`, `IMountOptionalAxes`, `IMountReadModel`, `IMountSiteTime`, `IMountEvents`, `IEventSink`, plus the port vocabulary (`PortVocabulary.hpp`) | Interfaces only — nothing to test. |
| **Adapters** | `lib/oat-adapters/src/adapters/` | `oat-types` + `oat-ports` + `oat-hal` | `ArduinoClock`, `ArduinoScheduler`, `SerialLogger`, `NullLogger`, `EepromPersistentStore`, `MountSettingsStore`, `StepperAxis`, `Tmc2209Driver`, `NullMotorDriver`, `SerialTransport` (both transports — the Wi-Fi path is `SerialTransport<128>`), `TinyGpsAdapter`, `MeadeCommandAdapter`, `InfoDisplayPanel`, the Meade protocol driver (`adapters/meade/`: `MeadeParser`, `MountStatusReport`, `PendingReplies`, `CommandAssembler`), the presentation/input helpers (`InfoDisplayLayout`, `ConsoleLog`, `ButtonDebounce`), the type overlays (`DayTime`, `Declination`, `Latitude`, `Longitude`) | Integration tests against a faked HAL (`test_adapters`). The three that still need a board (`MeadeCommandAdapter`, `WifiControl`, `Ssd1306InfoDisplay`) are compile-verified by the board builds instead, and `[env:native]` excludes them so the coverage number stays honest. |
| **HAL** | `lib/oat-hal/src/hal/` | `oat-types` + hardware libraries | Interfaces (`IGpioPin`, `ISerialPort`, `ISpiBus`, `II2cBus`, `IEeprom`, `IStepperMotor` (motion engine), `ITmcDriver`, `IOledPanel`, `ICharLcd`, `IButtonMatrix`, `ITimerService`, `ISystemClock`, `IWifiStack`), `InterruptCallback` (the ISR-to-function trampoline), `EepromLayout.hpp`, `InMemoryEeprom`, `WarningGuard.hpp`, plus per-platform backends (`arduino/`, `avr/`, `esp32/`, `rp2040/`). AVR wraps its vendored timer-ISR engines behind `InterruptStepperMotor`, exactly as the other platforms wrap their engine libraries. | Not host-tested; verified on hardware. |
| **App** | `src/app/` | all the layer libraries | Composition root: reads `Configuration*.hpp` into `MountConfig`, selects HAL backends, constructs adapters and controllers, owns the entry point | On-device smoke tests. |

### Dependency direction

```mermaid
graph TD
    APP["app/<br/>composition root"]
    ADAPTERS["adapters/<br/>port -> HAL glue"]
    PORTS["ports/<br/>domain interfaces"]
    CORE["core/<br/>pure domain logic"]
    TYPES["types/<br/>dependency-free vocabulary"]
    HAL["hal/<br/>hardware capabilities"]
    HW["Arduino, AccelStepper, TMCStepper,<br/>EEPROM, SSD1306, TinyGPS++"]

    APP --> ADAPTERS
    APP --> HAL
    APP --> PORTS
    APP --> CORE
    APP --> TYPES
    ADAPTERS --> PORTS
    ADAPTERS --> HAL
    ADAPTERS --> TYPES
    CORE --> PORTS
    CORE --> TYPES
    PORTS --> TYPES
    HAL --> HW
```

Adapters are the only layer that touches both a port and a HAL interface; that is their entire
responsibility. `core/` never sees a HAL type, and `hal/` never sees a domain concept such as RA
or DEC.

`types/` is a leaf: it includes nothing but the standard headers, so both `ports/` and `core/` can
name its value types without any cycle. A port names a type from `types/` when that type *is* the
vocabulary (`IMountSettings` returns a `types::DayTime`, a `types::Latitude`, a `types::Longitude`).
Those headers are pure data with no behaviour that could call back into the domain.

### The graph is a build artefact

Each layer is a local PlatformIO library under `lib/`, and its `library.json` declares the layers it
may use, so the direction above is stated to the build system rather than kept in prose:

| Library | Declares |
|---------|----------|
| `oat-types` | — |
| `oat-ports` | `oat-types` |
| `oat-core` | `oat-types`, `oat-ports` |
| `oat-hal` | `oat-types` |
| `oat-adapters` | `oat-types`, `oat-ports`, `oat-hal` |
| `src/` (app) | all of them, plus `boards/` |

The historical rules fall straight out of that graph: `oat-adapters` does not declare `oat-core`
("adapters never include core"), `oat-hal` does not declare `oat-ports` ("hal never includes
ports"), and `oat-ports` does not declare `oat-core` ("ports never includes core").

PlatformIO's Library Dependency Finder resolves the graph for the build, but it resolves an include
by *searching* the library include paths, so a cross-layer include the manifest does not declare
would still compile. `scripts/check_layering.py` closes that gap by comparing every cross-layer
`#include` with the including library's declared `dependencies`; the `layering` CI job runs it.

`[env:native]` compiles the inner layers with **no Arduino core in the include path**, so a vendor
header reaching `core/`, `ports/` or the framework-free part of `adapters/` is a compile error
rather than a lint finding. Platform-specific backends (`hal/avr/`, `hal/esp32/`, `hal/rp2040/`) stay
headers-on-demand from every board and are compiled only by their own platform:
`scripts/platform_backends.py` skips the other platforms' sources, which `build_src_filter` cannot
do for a library's sources.

### What still sits outside this layering

**Nothing is left outside it.** Phases 4–7 finished the command path, the motion path and the
controllers; Phase 8 emptied `src/`, slice by slice (8.1–8.10), and its exit criterion was that
`src/` holds nothing but directories. It does.

| Still outside | Why it is still there | What would finish it |
|---|---|---|
| ~~everything in `src/`~~ | **Phase 8 is complete: `src/` holds nothing but directories** (`adapters/`, `app/`, `core/`, `hal/`, `libs/`, `macros/`, `ports/`, `types/`). Every screen is a class in `app/ui/` compiled and tested on the host, the display and button backends are `hal/` behind ports, the settings format is an adapter, the type overlays are `adapters/`, the Meade protocol is `adapters/meade/`, the ports' vocabulary is `ports/PortVocabulary.hpp`, the shared value types are `types/`, and the loop is `app/MenuHost.hpp` | — |

---

## 4. File layout

Paths are relative to the repository root.

```text
OpenAstroTracker-Firmware/
├── ARCHITECTURE.md
├── PLAN.md
├── platformio.ini                       # one env per board + the `native` host-test env
├── matrix_build.py                      # multi-configuration firmware build driver
├── Configuration.hpp                    # board-independent defaults
├── Configuration_adv.hpp                # advanced defaults (steps, speeds, microstepping)
├── Configuration_local_<board>.hpp      # per-board configuration
├── Constants.hpp                        # board IDs, feature-flag values
├── Version.h
│
├── boards/                              # per-board pin maps
│   ├── AVR_MEGA2560/pins_<board>.h
│   ├── AVR_MKS_GEN_L_V1/
│   ├── AVR_MKS_GEN_L_V2/
│   ├── AVR_MKS_GEN_L_V21/
│   ├── ESP32_ESP32DEV/
│   ├── RAMPS/
│   ├── RP2040_JACKW01/
│   └── RP2040_SKR_PICO/
│
├── lib/                                   # ONE LOCAL PIO LIBRARY PER LAYER (section 5)
│   ├── oat-types/
│   │   ├── library.json                   # no layer dependencies
│   │   └── src/types/                     # DEPENDENCY-FREE VOCABULARY (std headers only)
│   │       ├── DayTime.cpp/.hpp
│   │       ├── Declination.cpp/.hpp
│   │       ├── Latitude.cpp/.hpp
│   │       ├── Longitude.cpp/.hpp
│   │       ├── RightAscension.cpp/.hpp
│   │       ├── MathUtil.hpp                 # clamp / adjustWrap / adjustClamp / arraySize
│   │       ├── Button.hpp                   # the panel/keypad key enum
│   │       ├── FocuserDirection.hpp         # focus direction enum
│   │       └── MountEvent.hpp               # MountEventType + MountEvent
│   │
│   ├── oat-ports/
│   │   ├── library.json                   # declares: oat-types
│   │   └── src/ports/                     # DOMAIN INTERFACES
│   │       ├── IClock.hpp
│   │       ├── IScheduler.hpp
│   │       ├── ILogger.hpp
│   │       ├── LogFormat.hpp                # opaque, PROGMEM-safe log format handle
│   │       ├── IPersistentStore.hpp
│   │       ├── IMountSettings.hpp           # typed view of the persisted settings
│   │       ├── IStepperAxis.hpp             # + AxisSnapshot, threading contract
│   │       ├── IMotorDriver.hpp
│   │       ├── IHomingSensor.hpp
│   │       ├── IEndSwitch.hpp
│   │       ├── IDisplay.hpp
│   │       ├── IButtons.hpp                 # debounced keys (PLAN.md 8.3)
│   │       ├── IInfoDisplay.hpp             # + InfoDisplayState
│   │       ├── ITransport.hpp               # + writeResponse (egress for deferred replies)
│   │       ├── IGps.hpp                     # + GpsFix
│   │       ├── IGyro.hpp                    # + GyroAngles
│   │       ├── IMountMotion.hpp             # what the command layer may ask the mount to do
│   │       ├── IMountConfiguration.hpp      # + IMountMotion: the adjustable settings
│   │       ├── IMountOptionalAxes.hpp       # focuser, AZ/ALT — no-ops when absent
│   │       ├── IMountReadModel.hpp          # coordinates, derived HA/LST, status strings
│   │       ├── IMountSiteTime.hpp           # latitude, longitude, clock (types:: types)
│   │       ├── IMountEvents.hpp             # subscribe/unsubscribe (deferred replies)
│   │       ├── IEventSink.hpp               # onMountEvent(const types::MountEvent &)
│   │       └── PortVocabulary.hpp           # direction bits, format selectors, StepperAxis, LocalDate
│   │
│   ├── oat-core/
│   │   ├── library.json                   # declares: oat-types, oat-ports
│   │   └── src/core/                      # PURE DOMAIN — no Arduino
│   │       ├── menu/                        # MenuModel + MenuLine: items, navigation, selector row (PLAN.md 8.1)
│   │       ├── EndSwitchState.cpp/.hpp      # end-switch limit state machine (PLAN.md 8.6)
│   │       ├── SiderealClock.cpp/.hpp       # LST and hour-angle math
│   │       ├── CoordinateMath.cpp/.hpp      # RA/DEC -> stepper positions (+ geometry prep)
│   │       ├── CalendarMath.cpp/.hpp        # date arithmetic, local -> UTC date
│   │       ├── CoordinateFormatter.cpp/.hpp # RA/DEC text formatting
│   │       ├── CoordinateRead.cpp/.hpp      # stepper positions -> RA/DEC
│   │       ├── ActivityState.cpp/.hpp        # status bits -> Parked/Slewing/… classification
│   │       ├── SyncAdjustment.cpp/.hpp       # zero-point correction a sync applies
│   │       ├── FirmwareVersion.cpp/.hpp      # VERSION -> EEPROM migration number
│   │       ├── PersistentConfig.cpp/.hpp     # store load + version migration + DEC limits
│   │       ├── CoordinateText.cpp/.hpp       # RA/DEC format table + menu cursor
│   │       ├── SlewStart.cpp/.hpp            # what starting a slew must do first
│   │       ├── ManualSlew.cpp/.hpp           # direction bits -> axis targets
│   │       ├── RelativeMove.cpp/.hpp         # per-axis preconditions of a nudge
│   │       ├── DecLimitClamp.cpp/.hpp        # DEC travel-limit policy ("0" = no limit)
│   │       ├── MountRuntimeSettings.hpp      # live EEPROM-backed motion settings
│   │       ├── SiteTime.cpp/.hpp             # latitude/longitude/LST + RA zero point + clock
│   │       ├── SiteTimeService.cpp/.hpp      # IMountSiteTime write protocol over SiteTime
│   │       ├── TrackingController.hpp/.cpp  # sidereal rate, tracker-stop compensation
│   │       ├── SlewController.hpp/.cpp      # slew state machine
│   │       ├── GuidingController.hpp/.cpp   # guide-pulse math and timing
│   │       ├── HomingController.hpp/.cpp    # hall-sensor / end-switch state machine
│   │       ├── ParkingController.hpp/.cpp   # park position and transitions
│   │       ├── FocusController.hpp/.cpp     # optional focus axis
│   │       ├── AzAltController.hpp/.cpp     # optional AZ/ALT axes
│   │       ├── MountState.hpp/.cpp          # typed mount-status enum API
│   │       ├── MountCoordinator.hpp/.cpp    # admission, axis grants, tick order, completion
│   │       ├── EventBus.hpp/.cpp            # PositionChanged, SlewStarted, Parked, ...
│   │       └── MountConfig.hpp              # runtime configuration struct
│   │
│   ├── oat-hal/
│   │   ├── library.json                   # declares: oat-types
│   │   └── src/hal/                       # HARDWARE CAPABILITIES
│   │       ├── IGpioPin.hpp
│   │       ├── ISerialPort.hpp
│   │       ├── ISpiBus.hpp
│   │       ├── II2cBus.hpp
│   │       ├── IEeprom.hpp
│   │       ├── IStepperMotor.hpp
│   │       ├── ITmcDriver.hpp
│   │       ├── IOledPanel.hpp
│   │       ├── ICharLcd.hpp
│   │       ├── IButtonMatrix.hpp
│   │       ├── ITimerService.hpp
│   │       ├── ISystemClock.hpp
│   │       ├── IWifiStack.hpp               # + ITcpListener/ITcpConnection/IUdpSocket
│   │       ├── EepromLayout.hpp             # storage layout constants
│   │       ├── InMemoryEeprom.hpp           # RAM-backed IEeprom (USE_DUMMY_EEPROM builds)
│   │       ├── WarningGuard.hpp             # PUSH/POP_NO_WARNINGS fallbacks for backends
│   │       ├── CriticalSection.hpp          # ISR-vs-main-loop mutual exclusion (saves/restores SREG)
│   │       ├── StepperMotorFactory.*        # axis role -> engine for the current platform
│   │       ├── arduino/                     # generic Arduino backends:
│   │       │   ├── ArduinoSystemClock.*     #   ISystemClock
│   │       │   ├── ArduinoGpioPin.*         #   IGpioPin
│   │       │   ├── ArduinoSerialPort.*      #   ISerialPort over any Stream
│   │       │   ├── ArduinoEeprom.*          #   IEeprom
│   │       │   ├── AccelStepperMotor.*      #   IStepperMotor (ESP32 + RP2040)
│   │       │   ├── CharLcd.*                #   ICharLcd over LiquidCrystal            (PLAN.md 8.2)
│   │       │   ├── I2cCharLcd.*             #   ICharLcd over LiquidTWI2 (MCP23008/17) (PLAN.md 8.2)
│   │       │   ├── U8x8CharLcd.*            #   ICharLcd over the 128x32 U8x8 menu panel (PLAN.md 8.2)
│   │       │   ├── AnalogKeyPad.*           #   IButtonMatrix over a resistive ladder  (PLAN.md 8.3)
│   │       │   ├── I2cExpanderButtons.*     #   IButtonMatrix over the MCP expander     (PLAN.md 8.3)
│   │       │   ├── Ssd1306Panel.*           #   IOledPanel over SSD1306Wire (128x64)   (PLAN.md 8.4)
│   │       │   └── OledFonts.hpp            #   the OLEDDisplay font tables            (PLAN.md 8.4)
│   │       ├── avr/                         # AVR timer-ISR engines and vectors:
│   │       │   ├── InterruptAccelStepper.h  #   vendored ISR-driven engine
│   │       │   ├── InterruptStepperMotor.hpp#   IStepperMotor over an ISR engine
│   │       │   ├── InterruptStepperFactory.hpp #  one factory per axis role
│   │       │   ├── StepperConfiguration.hpp #   engine types and slew/trk rates
│   │       │   └── TimerIsrVectors.cpp      #   TIMER1/3/4/5 ISR vectors
│   │       ├── esp32/                       # Esp32TimerService, Esp32WifiStack, JoystickButtons (PLAN.md 8.3)
│   │       └── rp2040/                      # Rp2040TimerService
│   │
│   └── oat-adapters/
│       ├── library.json                   # declares: oat-types, oat-ports, oat-hal
│       └── src/adapters/                  # PORT -> HAL GLUE
│           ├── ArduinoClock.hpp/.cpp        # IClock            <- ISystemClock          (done)
│           ├── ArduinoScheduler.hpp/.cpp    # IScheduler        <- Arduino yield()       (done)
│           ├── SerialLogger.hpp/.cpp        # ILogger           <- ISerialPort + clock   (done)
│           ├── NullLogger.hpp               # ILogger           null object for DEBUG_NONE builds (done)
│           ├── EepromPersistentStore.*      # IPersistentStore  <- IEeprom               (done)
│           ├── MountSettingsStore.hpp       # IMountSettings    -> EepromSettingsFormat (done)
│           ├── EepromSettingsFormat.hpp/.cpp# the persisted byte format over IPersistentStore (PLAN.md 8.5)
│           ├── StepperAxis.hpp/.cpp         # IStepperAxis      <- IStepperMotor         (done)
│           ├── Tmc2209Driver.hpp/.cpp       # IMotorDriver      <- TMCStepper            (done)
│           ├── NullMotorDriver.hpp          # IMotorDriver      null object for non-TMC builds (done)
│           ├── TinyGpsAdapter.hpp/.cpp      # IGps              <- TinyGPS++ + Stream    (done)
│           ├── GpsSidereal.hpp/.cpp         # LST from a GPS fix, over IGps  (PLAN.md 8.7)
│           ├── SerialTransport.hpp          # ITransport        <- ISerialPort (serial + Wi-Fi) (done)
│           ├── MeadeCommandAdapter.hpp/.cpp # IMeadeHandlers    <- the six mount ports (done)
│           ├── meade/                        # the LX200 protocol driver (driving adapter)
│           │   ├── MeadeParser.cpp/.hpp
│           │   ├── MeadeParserHelpers.cpp/.hpp
│           │   ├── CommandAssembler.hpp      # byte stream -> whole commands
│           │   ├── PendingReplies.hpp        # deferred replies owed to a host
│           │   ├── MountStatusReport.cpp/.hpp# the `:D#` status line
│           │   └── MeadeParser{Get,Set,Quit,Distance,Init,SyncControl,
│           │       Home,SlewRate,Gps,Focus,Movement,Extra}.cpp
│           ├── InfoDisplayLayout.cpp/.hpp   # RA/DEC -> panel pixels, markers, progress bar
│           ├── ConsoleLog.cpp/.hpp          # the boot console's fixed-capacity line ring
│           ├── ButtonDebounce.hpp/.cpp      # raw key + time -> committed key
│           ├── DayTimeText.cpp/.hpp         # the `%s` renderings for debug logs (no subclassing)
│           ├── WifiControl.hpp/.cpp          # Meade over TCP + SkyFi UDP discovery (done)
│           ├── TcpConnectionPort.hpp/.cpp    # ISerialPort over ITcpConnection (done)
│           ├── InfoDisplayPanel.hpp/.cpp    # IEventSink + refresh policy -> IInfoDisplay (PLAN.md 8.4)
│           ├── HallHomingSensor.hpp/.cpp    # IHomingSensor     <- IGpioPin              (done)
│           ├── GpioEndSwitch.hpp/.cpp       # IEndSwitch        <- IGpioPin              (done)
│           ├── LcdMenuDisplay.hpp/.cpp      # IDisplay          <- ICharLcd (all 3 menu panels) (PLAN.md 8.2)
│           ├── NullDisplay.hpp              # IDisplay          null object (DISPLAY_TYPE_NONE) (PLAN.md 8.2)
│           ├── DebouncedButtons.hpp/.cpp    # IButtons          <- IButtonMatrix + adapters::ButtonDebounce (PLAN.md 8.3)
│           └── Ssd1306InfoDisplay.hpp/.cpp  # IInfoDisplay      <- IOledPanel (128x64)   (PLAN.md 8.4)
│
│
├── src/                                   # entry point, app wiring, build glue (section 5)
│   ├── board/                           # THE TWO-FUNCTION LIFECYCLE
│   │   └── BoardLifecycle.hpp/.cpp      #   system_init() / system_tick(), the only names setup()/loop() use
│   ├── app/                             # COMPOSITION ROOT
│   │   ├── main.cpp                     # entry shim: setup() -> system_init(), loop() -> system_tick()
│   │   ├── BoardWiring.hpp/.cpp         # assembles the object graph for a board (done)
│   │   ├── SerialPump.hpp               # serial-control loop + transport construction (done)
│   │   ├── MotorWiring.hpp/.cpp         # builds every axis engine for the board (done)
│   │   ├── DriverWiring.hpp/.cpp        # builds + programs the TMC2209 UART drivers (done)
│   │   ├── SensorWiring.hpp/.cpp        # builds end switches and hall sensors (done)
│   │   ├── StepPump.hpp/.cpp            # the ISR/task step-generation pump (done)
│   │   ├── MountExecutor.hpp/.cpp       # the motion executor; IMountOptionalAxes (was src/Mount.*)
│   │   ├── MountExecutorSlew.cpp        # admission, start/stop, manual slew, speed, axis moves
│   │   ├── MountExecutorGuide.cpp       # guide pulses + drift alignment
│   │   ├── MountExecutorHoming.cpp      # homing, end switches
│   │   ├── MountExecutorOptionalAxes.cpp# AZ/ALT + focus
│   │   ├── MountExecutorConfig.cpp      # EEPROM load/migrate, hemisphere
│   │   ├── MountExecutorTick.cpp        # loop, delay
│   │   ├── MountExecutorWiring.cpp      # attach*, driver UART self-test
│   │   ├── AxisBank.hpp/.cpp            # owns the axes, drivers, sensors and their limits (done)
│   │   ├── BoardPresence.hpp            # compile-time "which parts does this board have" (done)
│   │   ├── MountReadout.hpp/.cpp        # all reads: IMountReadModel + IInfoDisplaySource (done)
│   │   ├── MountConfigBuilder.hpp       # Configuration*.hpp -> runtime MountConfig (done)
│   │   ├── ui/                          # UI SCREENS — Arduino-free, host-tested (PLAN.md 8.8)
│   │   │   ├── MenuHost.hpp/.cpp        #   the loop: current screen, key routing, throttles
│   │   │   ├── MenuScreen.hpp           #   enter / handleKey / render / tick
│   │   │   ├── MenuIds.hpp              #   menu ids + MAXMENUITEMS
│   │   │   └── screens/                 #   one file per screen (RA, DEC, HA, CAL, INFO, …)
│   │   └── test/                        # factory test console over ITransport (PLAN.md 8.9)
│   │
│   ├── macros/gcc/Macros.hpp            # PUSH/POP_NO_WARNINGS pragmas (force-included)
│   └── libs/                            # vendored libraries
│       ├── MappedDict/
│       └── TimerInterrupt/
│
├── unit_tests/
│   ├── test_core/                       # host tests for core/ (native env)
│   │   ├── test_main.cpp
│   │   ├── test_calendar.cpp
│   │   ├── test_coordinate_math.cpp
│   │   ├── test_coordinate_formatter.cpp
│   │   ├── test_sidereal.cpp
│   │   ├── types/
│   │   │   ├── test_daytime.cpp
│   │   │   ├── test_declination.cpp
│   │   │   ├── test_latitude.cpp
│   │   │   ├── test_longitude.cpp
│   │   │   └── test_right_ascension.cpp
│   ├── test_hal/
│   │   └── test_main.cpp
│   ├── test_ui/                         # screen renders, byte-compared (PLAN.md 8.8)
│   ├── test_adapters/                   # adapter + fake tests (native env, test_filter)
│   │   ├── test_main.cpp
│   │   ├── test_hal_fakes.cpp
│   │   ├── test_ArduinoClock.cpp
│   │   ├── test_SerialLogger.cpp
│   │   ├── test_EepromPersistentStore.cpp
│   │   ├── test_StepperAxis.cpp
│   │   ├── test_NullMotorDriver.cpp
│   │   ├── test_meade_pipeline.cpp      # a whole command through the driver
│   │   ├── test_info_display_layout.cpp # frozen panel pixels
│   │   ├── test_console_log.cpp
│   │   ├── test_button_debounce.cpp
│   │   └── meade/                       # one file per parser family + parser/helpers
│   │       └── test_Meade<Family>.cpp
│   └── test_common/
│       └── hal_fakes/                   # in-memory EEPROM, virtual GPIO, controllable clock
│           ├── FakeSystemClock.hpp      #   hal::ISystemClock + ports::IClock
│           ├── FakeGpioPin.hpp          #   hal::IGpioPin
│           ├── FakeSerialPort.hpp       #   hal::ISerialPort
│           ├── FakeStepperMotor.hpp     #   hal::IStepperMotor
│           └── FakeEeprom.hpp           #   hal::IEeprom
│
└── docs/
    ├── MEADE-PROTOCOL.md                # the LX200 command reference (the wiki generator's source)
    └── RP2040-WIRING.md
```

---

## 5. Cross-cutting rules

| Rule | Enforcement |
|------|-------------|
| `app/` and `adapters/` reach the platform only through a port or a HAL capability: the Arduino `String` headers are the only vendor includes they may name, and chip headers, pin maps, buses, the radio and vendor libraries are forbidden | `scripts/check_layering.py` (vendor isolation rule), run by the `layering` CI job |
| `core/` never includes `<Arduino.h>`, `String`, `Serial`, `millis()`, `LOG()`, or a board pin header | `scripts/check_layering.py`, run by the `layering` CI job; also a compile error in `[env:native]`, which has no Arduino core |
| `core/` and `ports/` contain zero feature `#ifdef`s | `scripts/check_layering.py`, run by the `layering` CI job; also a compile error in `[env:native]`, which has no Arduino core |
| `src/app/main.cpp` contains zero conditional directives: the entry point starts the app and runs it, and every board decision lives in `app/AppBootstrap.cpp` or a wiring module | `scripts/check_layering.py`, run by the `layering` CI job |
| Guards outside `hal/`, the `app/` wiring modules and `Configuration*.hpp` may only select **which hardware a build uses and how it is configured** — the audit rule of PLAN.md §4.3 | Code review, backed by the census in PLAN.md §0 and by `scripts/check_layering.py` for the host-tested layers |
| Nothing allocates after boot: no `new`, no `delete`, no STL or `etl::` container anywhere in the firmware | `scripts/check_layering.py` (allocation rule), run by the `layering` CI job |
| Every layer namespace sits inside `oat::`; no `namespace core`/`ports`/`adapters`/`hal`/`app`/`types`/`meade` is declared at the global scope | `scripts/check_layering.py` (namespace nesting rule), run by the `layering` CI job |
| `types/` depends on nothing but the standard headers; it never includes `core/`, `ports/`, `hal/` or `adapters/` | `lib/oat-types/library.json` declares no dependency, and `scripts/check_layering.py` rejects a cross-layer include that is not declared |
| `adapters/` never includes `core/`: the Meade driver and the presentation helpers reach the domain only through `ports/` and `types/` | `lib/oat-adapters/library.json` does not declare `oat-core`, and `scripts/check_layering.py` rejects an undeclared include |
| From PLAN.md Phase 8.8: `src/app/ui/` obeys the same rules as `core/` (it is compiled by `[env:native]` and host-tested), so a menu screen may reach hardware only through a port | `scripts/check_layering.py` scans `src/app/ui` with the `core/` rule set |
| `core/` and `ports/` never include `hal/` or `adapters/` (the dependency arrow only points down) | `scripts/check_layering.py`, run by the `layering` CI job; also a compile error in `[env:native]`, which has no Arduino core |
| `hal/` never includes `ports/`: a backend exposes a capability, and composing it to satisfy a port is the adapter's job | `scripts/check_layering.py`, run by the `layering` CI job; also a compile error in `[env:native]`, which has no Arduino core |
| `ports/` never includes `core/`: a port names the `types/` vocabulary it speaks and nothing that consumes it, so the arrow cannot turn back on itself | `scripts/check_layering.py`, run by the `layering` CI job; also a compile error in `[env:native]`, which has no Arduino core |
| Time comes from `IClock`; no direct `millis()` below `adapters/` | Interface contract |
| Logging goes through `ILogger`; no direct `Serial.print()` below `adapters/`, and `hal/` owns no logger at all — a backend that needs to trace reports through its caller | Interface contract |
| Configuration macros are read only in `app/` | CI grep check |
| Optional axes use a null object, never `#ifdef` branches | Code review |
| ISR-safe methods are named and documented on `IStepperAxis` | Interface contract |
| AVR builds link `-lprintf_flt` (`[avr_float_printf]` in `platformio.ini`) so `ILogger` still prints `%f` | Build config |
| String literals that outlive one call go in flash on AVR: `F("…")` for `String`/`print` paths and `OAT_SNPRINTF(buf, size, "…", …)` for printf paths — a plain literal is linked into `.data`, i.e. SRAM | Code review; `ramps` RAM budget (see PLAN.md) |
| Board-specific code (interrupt registers, pin mappings) lives only in `hal/<platform>/` | Code review |
| `Mount` is a legacy executor: it may hold sequencing and hardware writes, but every *decision* it makes belongs in `core/`. Its method list may only shrink, and the command layer no longer depends on it at all | Code review |
| Command handlers never block (`waitUntil*`, `Mount::delay()`, `while (millis() < …)`) | CI grep check |
| A controller mutates only its own `MountState` fields and never calls a peer controller | Code review |

---

## 6. Coordination and completion

Controllers are peers only in the type system: none calls another's mutating methods. Communication
uses three one-way channels.

| Channel | Direction | Carries | Example |
|---------|-----------|---------|---------|
| `core/MountState` | pull, `const` | current truth as typed enums | `SlewController` reading `state.tracking()` for tracker-off compensation |
| `core/EventBus` | push, fire-and-forget | facts that already happened | `SlewCompleted` → display repaint, pending reply completion |
| `core/MountCoordinator` | request → ack | anything that changes another controller's behaviour | `:MS#` suspends tracking and stops guiding |

Events are facts, never requests: an event named `StartSlew` is a request and belongs in the
coordinator API, otherwise completion and causation become indistinguishable. Each controller writes
only its own `MountState` fields and may read all of them. Event payloads are POD, bus capacity is
fixed (no heap), and events published during a controller update are queued and drained after the
tick — never dispatched inline, which would re-enter the controller that is mid-update.

### `MountCoordinator`

One instance per firmware, constructed in `app/`. It is the only object that holds all controllers
and the only caller of their mutating methods.

- **Admission** — one decision table for conflicting requests, tested on the host.
- **Axis ownership** — RA and DEC each have two `IStepperAxis` instances (slew/track, slew/guide),
  so two logical roles drive one physical actuator at different microstep resolutions. Exactly one
  `MotionOwner` (Tracking, Slew, Guide, Home, Park, Focus, AzAlt) holds a physical axis at a time.
  This is arbitration over the machine, not over a timer: today's AVR backend happens to share
  Timer3/Timer4/Timer5 between those roles and serialises them in `hal/`, but a board whose driver
  generates its own steps needs the same domain-level mutual exclusion and no timer at all.
- **Tick order** — `now = clock.now()` → poll inputs → controllers in fixed order
  (`Slew → Tracking → Guide → Home → Park → Focus → AzAlt`) → resolve completion and release grants
  → scan deadlines → drain `EventBus` → complete pending replies.
- **Completion and timeouts** — every request gets an id; completion comes from the owning
  controller's terminal state or from an `IClock` deadline.
- **Domain entry point** — `requestSlew`, `requestPark`, `requestHome`, `requestStop`,
  `requestGuide`, plus `state()`.

Admission preserves the firmware's current behaviour — requests are last-wins and each cancels only
what it conflicts with — with one deliberate fix: a goto during parking is refused, because today it
retargets the axes while `STATUS_PARKING` suppresses `isSlewingDECorRA()`.

| Request ↓ / Active → | Idle/Tracking | Slewing | Guiding | Homing | Parking |
|---|---|---|---|---|---|
| Goto slew | accept, suspend tracking | accept, retarget | accept, stop guide | accept, retarget | reject |
| Manual slew | accept, suspend tracking | accept, retarget | accept, stop guide | accept, retarget | reject |
| Park | accept | stop all, then accept | stop guide, then accept | stop all, then accept | idempotent |
| Guide pulse | accept if tracking, else ignore | ignore | accept, extend | ignore | ignore |
| Home | accept | accept, retarget | accept, stop guide | restart | accept |
| Focus / AzAlt | accept | accept | accept | accept | accept |

The `isParking()` gate in `startSlewing()`, `stopGuiding()` in the slew and home entry points, and
the "only while tracking" rule in `guidePulse()` are the current implementation of these cells; the
coordinator makes them explicit, single-sourced and tested.

`Mount` is a compatibility facade over the coordinator during migration; no coordination logic lives
in it.

### `Mount` vs `MountCoordinator`

They are not two versions of the same object. The coordinator is a new domain component; `Mount` is
the old one dissolving into it one responsibility at a time.

| | `MountCoordinator` | `Mount` |
|---|---|---|
| Layer / path | `core/` — part of the final layering | `app/MountExecutor.*` — the composition root's, not the domain's |
| Lifetime | permanent; the domain entry point | legacy; it survives for the menu screens and the status panel, which are the last UI call sites |
| Owns | controllers, `MountState`, `EventBus` wiring, axis grants, deadlines | nothing |
| Drives time | `update(now)`, exactly once per app tick | never |
| API | `request*`, `update`, `state()` | only the methods legacy call sites still use |
| Called by | `app`, and through its ports `MeadeCommandAdapter` | menus, `SSD1306_128x64_Display` (through `InfoDisplayPanel`), the `EPROMStore` overlay, `testmenu` |
| Logic | admission, ordering, completion, timeouts | none — one delegating line per method |
| State | authoritative | none; `_mountStatus`, `_stepper*`, `_driver*` all move out |

Four rules keep them from collapsing into each other:

1. The coordinator exposes nothing but requests, `update()` and `state()`.
2. The facade holds no members beyond its dependencies, validates nothing and sequences nothing.
3. New code calls the coordinator; the facade's method list may only shrink.
4. If the facade's surface starts mirroring the coordinator, delete it. The menu screens no longer
   reach it — they take `app::UiPorts` — so what keeps it alive is the object graph itself: `Mount`
   still owns the axes and is what the composition root builds and ticks.

The 116 public methods of `Mount` are redistributed, not renamed:

| Cluster today | New home |
|---|---|
| motion commands (`startSlewing*`, `park`, `guidePulse`, `stop*`, `focus*`, `moveAZALTToHome`, `findHomeByHallSensor`) | coordinator requests → controllers |
| status queries (`isSlewing*`, `isGuiding`, `mountStatus`, `getStepperProgress`) | `MountState` reads; the progress arithmetic is already `core::SlewProgressReport` |
| coordinate math / formatting (`calculateLst`, `calculateRAandDECSteppers`, `RAString`) | `core/` algorithms (done in Phase 1; `checkRALimit` joined them in Phase 6 as `core::RaTrackingLimit`) |
| site and time (`getLocalDate`, `setLatitude`, `setLST`, `setHA`, the UTC offset) | `core::SiteTime` holds the values; `core::SiteTimeService` implements the write protocol (persist, re-anchor the sidereal time, flip the hemisphere) — off the facade |
| configuration and persistence (`readConfiguration`, `setStepsPerDegree`, limits, calibration, homing offset) | `IPersistentStore` + `MountConfig` |
| hardware bring-up (`connectToDriver`, `testRA_UART_TX`) | `app/` composition root + `hal/`. Axes, drivers, end switches and homing sensors are already there: `app::attachSteppers()`, `attachDrivers()` and `attachSensors()` build them, and `Mount` only wires them in |
| loop and ISR (`loop`, `interruptLoop`, `delay`, `waitUntil*`) | `update()`, the platform ISR, or deleted |
| UI and diagnostics (`getStatusString`, `getMountHardwareInfo`, `getNumCommandsReceived`) | display adapters, `EventBus` subscribers, `MountState`. The panel is already off this list: `InfoDisplayPanel` owns it and ticks it from the loop |

### Waiting and answering

The LX200 protocol is poll-based: `:MS#`/`:MA#` acknowledge and the host observes progress through
`:D#`/`:Gm#`. Handlers therefore come in three shapes:

| Shape | Reply | Mechanism |
|---|---|---|
| **Immediate** | computed now | read `MountState` (`:Gm#`, `:Gd#`, `:D#`) |
| **Request/ack** | accepted or protocol error now; completion polled | `coordinator.request*()` (`:MS#`, `:PS#`, `:Q#`) |
| **Deferred reply** | only at completion | `PendingReply` slot (`:gT#` GPS, drift alignment) |

A deferred handler takes a slot in `adapters/meade/PendingReplies` instead of answering, and the
adapter reports "no bytes yet" rather than "no bytes". The table is a fixed-capacity (4),
heap-free array of `{correlation, ITransport *out, MountEventType completesOn, ReplyKind kind,
deadlineMs}`; `adapters/MeadeCommandAdapter` subscribes to the mount's event stream
(`ports::IMountEvents`), formats the wire bytes for the entry a completion event matches, and
writes them through `ITransport::writeResponse()`. Keeping the requesting transport in the entry
is what lets serial and Wi-Fi coexist — `transportGone()` drops a peer's entries when its
connection closes. Matching is by event rather than by correlation because `MountEvent` is two
bytes and carries no id; two entries waiting on the same event complete oldest-first.

Every entry has an `IClock` deadline, checked on each main-loop tick; expiry produces the
protocol's failure reply, so a host never hangs.

Handlers never block — no `waitUntilStopped`, no `waitUntilAllStopped`, no `Mount::delay()`, no
`while (millis() < …)`. Blocking does not stop stepping (the ISR or the ESP32 task owns that), but it
starves the AVR serial ring buffer, freezes the display and skips coordinator ticks.

**One bounded exception, and it is not a wait loop for the mount.** `:gTnnn#` (GPS) probes the GPS
once and gives up after at most 250 ms, answering `0` for "not ready yet" — which
`docs/MEADE-PROTOCOL.md` documents as the answer to retry on. It cannot become deferred: the GPS is
pumped by the Ha/GPS menu screen, so in serial control there is nothing to produce the fix and the
reply would only ever arrive on its deadline. Making it truly asynchronous needs a GPS tick in the
main loop, which is a separate change and unverifiable without the hardware.

### What the composition root wires today

`src/app/BoardWiring.cpp` is the composition root: one translation unit, definitions in construction
order, nothing below it constructs a backend or reads a `Configuration*.hpp` macro. It owns the clock,
scheduler and logger, the EEPROM backend and the settings store, the display/menu singletons, the
enable pins this board compiles in, the `Mount` itself, the optional status panel and the Wi-Fi
controller. `src/app/main.cpp` holds `setup()`; `src/app/SerialPump.hpp` holds the serial-control
loop. `Mount` receives one `MountDeps` value with the clock, the scheduler, the logger, the typed
settings store and the driver enable pins.

- A board without AZ/ALT/Focus gets no `MountDeps` entry for that axis, so no RAM goes to a pointer
  nothing reads; each enable pin costs a pointer plus a two-byte `ArduinoGpioPin`.
- With `DEBUG_LEVEL == DEBUG_NONE` the root installs `adapters::NullLogger` instead of
  `SerialLogger`: `OAT_LOG()` compiles out, so a serial sink would be a vtable and a few bytes of
  the ATmega2560's 8 KB spent on calls that can never happen.
- The three loop flags (`inStartup`, `okToUpdateMenu`, `quitSerialOnNextButtonRelease`) are declared
  in `app/LoopState.hpp` and defined here: they belong to the loop, and the guided startup and the
  serial host both take the display away from the menu, which is why the menu has to know. The
  `extern`s for `RAselect`/`DECselect`/`HAselect` and the `TinyGPSPlus gps` global are gone — the
  screens that read them were converted, and the GPS adapter owns its own decoder (deleting the
  global gave back 181 B of SRAM on every board with a receiver).
- `EEPROMStore` keeps its static facade for the menu screens and the Meade adapter. It is handed the
  same `IPersistentStore` and `ILogger` here (`setStore`, `setLogger`), and `Mount` reaches the typed
  settings through `ports::IMountSettings` instead of naming the facade.

---

## 7. How a command flows

```text
Serial or Wi-Fi bytes
   │
   ▼
adapters/SerialTransport  ──(ITransport)──┐   (the Wi-Fi path is SerialTransport<128>)
adapters/SerialTransport  ──(ITransport)──┘
   │
   ▼
adapters/meade/MeadeParser        # pure: classifies the command, parses suffixes
   │
   ▼
adapters/MeadeCommandAdapter      # implements IMeadeHandlers
   │
   ├── immediate ────────────────► reply bytes via ITransport::write()
   │
   ├── request/ack ──► core/MountCoordinator.request*()
   │                        │
   │                        ▼
   │                   core controllers   # Slew, Tracking, Guide, Home, Park, ...
   │                        │
   │                        ▼
   │                   IStepperAxis → adapters/StepperAxis → hal/<platform>
   │
   └── deferred ─────► PendingReply{correlation, out, deadline}
                            ▲
                            │ completion events
                       core/EventBus  ◄── controllers, MountState
```

Replies leave through the same transport object that carried the command. Displays are not called by
controllers either: they subscribe to `core/EventBus`.

---

## 8. Adding to the architecture

Where a change goes, by kind. The rule behind every row is the same: **decide in `core/`, describe
the need in `ports/`, touch hardware only in `hal/` and `adapters/`, and wire the last step in
`app/`.**

| You are adding | Put it in | Test it with |
|---|---|---|
| A **Meade command** | the family handler in `adapters/meade/MeadeParser*.cpp` + a method on the matching `IMeade*Handlers`, then the method body in `MeadeCommandAdapter` | `unit_tests/test_adapters/meade/` (wire bytes) and `test_adapters/test_meade_pipeline.cpp` (a whole command) |
| A **domain decision** (a rule, a state machine, an algorithm) | a `core/` class or a static function on one; no Arduino, no ports unless it needs time or hardware | `unit_tests/test_core/`, with fakes from `test_common/hal_fakes/` |
| A **hardware capability** | an interface in `lib/oat-hal/src/hal/`, plus one backend per platform under `hal/<platform>/` | the board builds; behaviour on the bench |
| A **port → hardware binding** | an adapter in `lib/oat-adapters/src/adapters/`, `final`, holding HAL references | `unit_tests/test_adapters/` over `fakes::Fake*` |
| A **persisted setting** | a field in `hal/EepromLayout.hpp`, an accessor pair on `ports::IMountSettings`, the read/write in `EepromPersistentStore` + `MountSettingsStore` | `test_hal/test_eeprom_layout.cpp` (layout), `test_adapters` (round-trip) |
| An **optional axis or peripheral** | a port entry that is a no-op when absent (the null-object shape), not an `#if` | the null object's no-op behaviour, plus the board that has it |
| A **status panel element** (128×64) | the field that feeds it in `ports::InfoDisplayState`, the drawing in `adapters::Ssd1306InfoDisplay` with the arithmetic in `adapters::InfoDisplayLayout`; the panel's refresh policy is a `ports::IEventSink` subscriber fed by `core::EventBus` and ticked from the loop — never called by the executor | `test_adapters/test_info_display_layout.cpp` (frozen pixels) and the board with the panel |
| A **menu screen element** | the row it renders in the screen under `src/app/ui/screens/`, composed via `core::MenuLine`; the string only, never the glyph — the adapter owns glyphs and arrows | `unit_tests/test_ui/` (byte-compared rows), `HARDWARE_TESTS.md` on the bench |
| A **display or keypad backend** | a `hal/<platform>/` backend implementing `hal::ICharLcd` / `hal::IOledPanel` / `hal::IButtonMatrix`, plus one selection line in `app/BoardWiring.cpp` | the board build; the bench |
| A **board** | `boards/<board>/pins_<board>.h`, `Configuration_local_<board>.hpp`, a PIO env, and the branch in `src/app/BoardWiring.cpp` | `python matrix_build.py -b <board>` |

Two things never move inwards: a library name (belongs in `hal/`) and a wire format (belongs in
`adapters/meade/`). One thing never moves outwards: a decision.

**Pick the handler shape before writing a Meade command** (§6): *immediate* when the answer already
exists in `MountState`, *request/ack* when the host can poll `:D#`, *deferred* only when the
protocol wants the answer at completion and there is something to complete it.

**When a rule conflicts with another controller**, add a row to the coordinator's admission table
and a test for it; do not call the peer controller directly.

---

## 9. Framework independence

The firmware runs on three very different runtimes (an 8-bit AVR with an interrupt-stepper library,
a dual-core ESP32 on FreeRTOS, an RP2040 with an Arduino core) and on the host, for its tests. That
is only survivable while the runtime stays at the edges, so the property is stated as an invariant
rather than an aspiration:

> **Swapping the OS, the runtime or the build system is bounded to `oat-hal`, the entry shim and the
> composition root.** Nothing else in the tree has to change.

What that means concretely, and where each part of it is enforced:

| Concern | Where it lives | Enforced by |
|---|---|---|
| The Arduino entry points (`setup`/`loop`) | `src/app/main.cpp` — two lines, no conditional directive | `scripts/check_layering.py` (entry-point rule) |
| The lifecycle the entry point calls | `src/board/BoardLifecycle.cpp` — `system_init()` / `system_tick()` | code review; nothing else may be called from the shim |
| Vendor headers, chip headers, pin maps, vendor libraries | `lib/oat-hal/src/hal/<platform>/` | the `native` build has no Arduino core, and `scripts/check_layering.py` forbids the headers in `app/`/`adapters/` |
| The object graph and the board selection | `src/app/BoardWiring.cpp` + the wiring modules beside it | one `#if` per hardware choice, each next to the wiring it selects |
| Configuration | `Configuration*.hpp` → `app/BoardPresence.hpp` (typed constants) → `app/ConfigBuilder.hpp` (runtime structs) | the macros are read in `app/` only; every layer below receives objects |
| Time, pins, buses, EEPROM, the radio | `ports/` + `hal/` | the host tests implement the ports; the platform calls are only in the HAL backends |

The one deliberate exception is `String`. The Meade wire protocol and the menu text are written in
it, and on the RP2040 core `String` *is* `arduino::String`, so any header that exposes one has to
include the header that declares it. `app/` and `adapters/` may therefore include `<Arduino.h>` /
`<WString.h>` — and nothing else from outside — while `core/`, `ports/`, `types/` and `app/ui/` may
not name them at all. `scripts/check_layering.py` draws exactly that line.

The document's example vocabulary (`IGpio`, `IUartBus`, `IStepper`, `Tmc2209Adapter`,
`CelestialMath`, `Lx200Parser`, …) is **not** adopted: the current names are the firmware's own and
are authoritative (see PLAN.md §2 D1–D5). The next runtime — whatever it is — implements the
`hal/` interfaces and calls `system_init()`/`system_tick()`; no name in the domain has to move.
