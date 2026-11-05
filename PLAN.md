# PLAN — Completing the generic hexagonal architecture

> **Scope.** This plan closes the gap between the firmware as it exists today and the *generic,
> architectural proposals* in `astrophotography_mount_firmware_architecture.md`. The document's
> concrete details — board names, chip families, toolchain flags, the CMake/CTest host path, the
> Zephyr/Devicetree migration, **and its example class/interface vocabulary** — are examples, not
> requirements. They are ignored here.
>
> What this plan does take from the document is its architecture, which is generic:
>
> 1. **Hexagonal layering with dependency inversion** — `app` → `core` → `ports`; `adapters` glue
>    ports to `hal`; dependencies point inward only.
> 2. **Each layer is a local PlatformIO library** with a declared dependency graph, so PIO — not a
>    Python script — resolves and enforces who may include whom.
> 3. **Framework independence** — the OS/runtime and the silicon live only behind
>    `ports`/`adapters`/`hal`; no vendor header appears in the inner layers.
> 4. **One namespace** for the whole firmware (`oat::`).
> 5. **Zero dynamic allocation** — no `new`/`delete`/`std::vector`/`std::string` after boot; the
>    object graph is statically allocated in a composition root.
> 6. **A coherent port/adapter/core vocabulary** — OS time, steppers, GPIO, buses, timers,
>    tilt/GNSS/NVM sensors, motion planning, celestial math and protocol parsing. The *current*
>    names are kept (see §2 D1–D5).
> 7. **Configuration normalised to typed constants, read exactly once** in the composition root.
> 8. **A thin entry point** over a `system_init()`/`system_tick()` lifecycle.
> 9. **100% host-testable domain** — `pio test -e native`.
> 10. **Deterministic concurrency primitives** — lock-free fixed-capacity buffers.
>
> It **supersedes** the previous `PLAN.md` (Phases 1–11). Those phases — hexagonal layering, the
> `MountCoordinator`/controller split, the Meade protocol driver, the host-tested UI, the emptied
> `src/` top level, and the configuration-struct migration — are **done** and recorded in
> [`ARCHITECTURE.md`](ARCHITECTURE.md). This plan keeps their guarantees and adds the remaining,
> spec-driven work.

---

## 0. Validation summary — generic proposals vs. current state

The "Current state" column below is the tree **as the plan was written**; the "Verdict" column is
where each gap ended up. All eleven are closed — with the deviations each phase's **Outcome** note
records (the `String` exception in G4, the staying ETL flag in G5, and the single shared
composition root rather than eight per-board ones in G10).

| # | Generic proposal | State at plan time | Verdict |
|---|---|---|---|
| G1 | Hexagonal layers `app/core/ports/adapters/hal` | Present, plus an extra dependency-free `types/` leaf (compatible — keep it) | ✅ aligned |
| G2 | Layers as **local PIO libraries** with declared dependencies; PIO resolves/enforces the graph | Layers were plain `src/` folders, enforced by a Python script | ✅ done (Phase 12): `lib/oat-*` + `library.json`; `scripts/check_layering.py` checks the graph, since PIO's LDF cannot fail an undeclared include |
| G3 | Single namespace `oat::` (`oat::core`, `oat::ports`, …) | Bare `core`, `ports`, `adapters`, `hal`, `app`, `types`, `meade` | ✅ done (Phase 13) |
| G4 | Framework independence: no vendor header in `app/`, `core/`, `ports/`, `adapters/` | `core/`/`ports/`/`types/` clean; `app/` 9 and `adapters/` 6 files included `<Arduino.h>` | ✅ done with one documented exception (Phase 15): `adapters/` is Arduino-free; `app/` and three adapter headers keep `<Arduino.h>`/`<WString.h>` for `String` |
| G5 | Zero dynamic allocation (no `new`/`delete`/STL containers) | ~56 `new`/`delete` sites | ✅ done (Phase 14); ETL stays as a transitive header dependency of the vendored AVR engine |
| G6 | Port vocabulary (OS time, steppers, GPIO, buses, timers, tilt/GNSS/NVM) | Present under current names (`IClock`, `IStepperAxis`+`IMotorDriver`, `IGpioPin`, `ISerialPort`+`II2cBus`, `ITimerService`, `IGyro`, `IGps`, `IPersistentStore`) | ✅ keep as-is (§2 D2–D4) |
| G7 | Adapter vocabulary (driver ICs, null objects, GPS, gyro) | Present (`Tmc2209Driver`, `NullMotorDriver`, `Mpu6050Gyro`, `TinyGpsAdapter`) | ✅ keep as-is (§2 D3) |
| G8 | Core vocabulary (motion planning, celestial math, protocol parsing) | Present (`SiderealClock`, `CoordinateMath`, `SlewProgressReport`; LX200 parser in `adapters/meade/`) | ✅ keep as-is (§2 D1) |
| G9 | Config normalised to typed constants, read once in the composition root | Centralised in `app/BoardPresence.hpp` + `app/ConfigBuilder.hpp` | ✅ already true (Phase 16 documented it and added no second header) |
| G10 | Thin entry over `system_init()`/`system_tick()` + per-board composition roots | Only `setup`/`loop` in `app/main.cpp`; graph in `app/BoardWiring.cpp` | ✅ entry/lifecycle done (Phase 16); per-board `board_init.cpp` deliberately not split (see the Outcome note) |
| G11 | Lock-free fixed-capacity `RingBuffer<uint8_t, 256>` for RX bytes | Absent | ✅ done (Phase 17) as `types::RingBuffer` + `hal::RingBufferedSerialPort` |

### Accuracy notes on `ARCHITECTURE.md` (as it stood when the plan was written)

- The layering, file inventory and Phases 1–11 progress log were **accurate** against the tree.
- One inaccuracy: §2 said the firmware "uses standard C++ and `etl::` where a container is
  required". `etlcpp/Embedded Template Library` was declared in [`platformio.ini`](platformio.ini)
  with `-D ETL_NO_STL`, but **no source file included `<etl/...>` directly**, so the sentence read
  as if the firmware used ETL containers. It does not. Phase 14 established the real story: ETL is
  a *transitive header dependency* of the vendored AVR interrupt-stepper engine, whose headers are
  compiled from our translation units — so the flag has to stay — and §2 now says exactly that.

---

## 1. Gap inventory

Grouping the table above into work items, ordered by dependency:

1. **G-libraries** — turn each layer into a local PIO library with a declared dependency graph;
   delete the Python architecture check (G2).
2. **G-namespace** — adopt `oat::` everywhere (G3).
3. **G-allocation** — remove all `new`/`delete`, statically allocate the object graph (G5).
4. **G-isolation** — purge vendor headers from `app/` and `adapters/` (G4). **This is the
   framework-independence property** and the single most important remaining item.
5. **G-entry** — thin entry shim + `oat::board::system_init()/system_tick()` + per-board
   composition roots (G10).
6. **G-flags** — move config normalisation into a dedicated header read only by the composition
   root (G9).
7. **G-ringbuffer** — lock-free RX ring buffer in `core/` (G11).

---

## 2. Decisions (document ↔ current)

The document's example vocabulary is **not** adopted; the current architecture is authoritative.
These are final decisions, not open questions.

| # | Decision |
|---|---|
| D1 | **LX200 parser stays in `adapters/meade/`.** It is not extracted into `core/`. Keeping the protocol in an adapter makes adding another protocol later possible without touching `core/`. |
| D2 | **Bus/MCU interfaces stay `hal/` capabilities** (`ISerialPort`, `II2cBus`, `IGpioPin`, `ITimerService`). They are not moved into `ports/`. |
| D3 | **Stepper tiering stays as-is** — `hal::IStepperMotor` (engine) / `ports::IMotorDriver` (driver IC) / `ports::IStepperAxis` (domain axis). No change, no duplication, no low-level `IStepper` port. |
| D4 | **Clock API stays as-is** — `delay`/`delayMicroseconds` on `hal::ISystemClock`. No `sleep_ms` rename or alias. |
| D5 | **`types/` stays** as the dependency-free leaf, under `oat::types`, as the leaf library `oat-types`. |

Consequence: there is no renaming/aliasing phase; the document's `IGpio`/`IUartBus`/`IStepper`/
`Tmc2209Adapter`/`CelestialMath`/`Lx200Parser` names are examples and do not appear in this tree.

---

## 3. Phases

Phases are ordered so each lands with the tree still building. Gates use the §5 verification
matrix. Phase numbering continues the repository's convention (Phases 1–11 are complete).

### ✅ Phase 12 — Layers as local PIO libraries, drop the Python check (G-libraries)

**Goal:** dependency direction becomes a *build-system property*: each layer is a local PlatformIO
library with a `library.json` that declares its dependencies, and `app` consumes the libraries.
PIO's Library Dependency Finder resolves the graph and fails an undeclared cross-layer include.
[`scripts/check_architecture.py`](scripts/check_architecture.py) and its CI job are deleted.

**Target library graph** (one library per layer):

| Library | Declared dependencies |
|---------|-----------------------|
| `oat-types` | — |
| `oat-ports` | `oat-types` |
| `oat-core` | `oat-types`, `oat-ports` |
| `oat-hal` | `oat-types` |
| `oat-adapters` | `oat-types`, `oat-ports`, `oat-hal` |
| `app` (`src/`) | all of the above + `boards/` |

The current rules fall out of the graph: `oat-adapters` not declaring `oat-core` = "adapters never
include core"; `oat-hal` not declaring `oat-ports` = "hal never includes ports"; `oat-ports` not
declaring `oat-core` = "ports never includes core".

1. Move each layer out of `src/` into its own library directory (e.g. `lib/oat-types/`,
   `lib/oat-ports/`, `lib/oat-core/`, `lib/oat-hal/`, `lib/oat-adapters/`), each with a
   `library.json` (`name`, `version`, `dependencies`, include/src dirs). Point
   [`platformio.ini`](platformio.ini) at them via `lib_dir`/`lib_extra_dirs` and adjust include
   paths so each library includes its peers **by name**, not by relative folder path.
2. Make `[env:native]` compile **only the host-safe set** — `oat-types`, `oat-ports`, `oat-core`,
   the host-safe `oat-adapters` subset, and the host-tested `app/ui` — with **no Arduino core in
   the include path**. A vendor include in an inner library is then a *compile error* on the host,
   which replaces the Python vendor-header lint (§G4).
3. Delete [`scripts/check_architecture.py`](scripts/check_architecture.py) and its CI job. Keep
   only the trivial, script-free gates the repo still wants (e.g. "entry has zero conditionals" as
   a one-line CI grep).
4. Update `ARCHITECTURE.md` §5 (cross-cutting rules) to point at the library graph + native build
   as the enforcement mechanism.

**Gate:** every env builds with PIO resolving the graph; `native` green; the Python check is
deleted; no undeclared cross-layer include remains (PIO fails on them).

**Outcome.** Layers live in `lib/oat-types`, `lib/oat-ports`, `lib/oat-core`, `lib/oat-hal`,
`lib/oat-adapters`, each with a `library.json` that declares its dependencies. Two things the plan
assumed turned out to need a mechanism of their own:

* PIO resolves an include by *searching* the library include paths, so it does **not** fail an
  undeclared cross-layer include. `scripts/check_layering.py` (which replaces
  `scripts/check_architecture.py`) does that comparison against the manifests, and keeps the
  hardware-free and entry-point rules. The CI job is renamed `layering`.
* `build_src_filter` cannot reach a library's sources, so the per-platform HAL backends are
  selected by `scripts/platform_backends.py` (a build middleware): a board compiles only its own
  platform's backends while every backend's headers stay reachable.

`[env:native]` compiles the inner layers straight from their sources (`lib_ignore` + `-I`), so the
host build still has no Arduino core.

### ✅ Phase 13 — Adopt the `oat::` namespace (G-namespace)

**Goal:** the whole public surface is `oat::core`, `oat::ports`, `oat::adapters`, `oat::hal`,
`oat::app`, `oat::types`, `oat::board` (and `oat::adapters::meade`).

1. Mechanical wrap: `namespace core` → `namespace oat { namespace core { … }}` (and the same for
   `ports`, `adapters`, `hal`, `app`, `types`, `meade` → `oat::adapters::meade`). Do this with a
   scripted rewrite (the namespace blocks are regular and the tree is clang-formatted), then
   `clang-format` v12 and review the diff.
2. Do not introduce aliases for the document's example vocabulary — the current names stay
   authoritative (see §2 D1–D4).

**Gate:** full matrix build + `pio test -e native` green;
`git grep -n '^namespace \(core\|ports\|adapters\|hal\|app\|types\|meade\)$'` returns nothing
outside `src/libs/`.

**Outcome.** Done as scripted (brace-matched namespace blocks, then every qualified reference
re-pointed). The plain-text grep gate is a nesting rule in `scripts/check_layering.py` instead: a
layer namespace that is not inside `namespace oat` is a violation, which is what the grep was
approximating. `meade` became `oat::adapters::meade`. Comments keep the short spellings, and user
facing strings were left untouched.

### ✅ Phase 14 — Zero dynamic allocation (G-allocation)

**Goal:** no `new`/`delete`/STL container anywhere in `src/` outside `src/libs/`; the object graph
is statically allocated in the composition root.

1. Audit the ~56 sites. Classify: (a) object-graph wiring in `app/` (`MotorWiring`,
   `DriverWiring`, `SensorWiring`, `AppBootstrap`, `TestMenu`), (b) HAL factories
   (`StepperMotorFactory`, `InterruptStepperFactory`, `Esp32WifiStack`), (c) adapter internals
   (`Tmc2209Driver`, `TinyGpsAdapter`, `WifiControl`).
2. Replace (a) with **static storage**: composition-root objects become file-scope `static`
   instances sized by the maximum axis count, injected by reference. Factories return references
   into static storage (indexed by axis role) instead of `new`.
3. Replace (b) the same way; the stepper factories return `&` to statically-sized per-role engines.
4. Replace (c): `TinyGpsAdapter`'s runtime `new TinyGPSPlus()` becomes a by-value member (or a
   static buffer); `Tmc2209Driver`'s `TMC2209Stepper` becomes an in-place member; `WifiControl`'s
   per-connection `TcpConnectionPort`/`SerialTransport` move to a fixed pool sized by max clients.
5. Drop any `delete` (none should remain once construction is static).
6. Remove the unused ETL dependency (`etlcpp/Embedded Template Library` in
   [`platformio.ini`](platformio.ini)) and its `-D ETL_NO_STL` flag; fix the `ARCHITECTURE.md` §2
   `etl::` sentence.

**Gate:** `grep -rn 'new \|delete ' src/ | grep -v src/libs/` empty; `ramps` RAM not increased
(ideally reduced); all envs + `native` green.

**Outcome.** No `new`/`delete` remains; the rule is a stripped-comments check in
`scripts/check_layering.py` (so prose and `= delete` do not trip it). Two deviations:

* **ETL had to stay.** The vendored AVR interrupt-stepper engine is header-only for us and uses
  `etl::delegate`, so ETL's headers are compiled by *our* translation units and avr-gcc has no
  `<type_traits>` for ETL's STL mode. The `lib_deps` entries are gone (the engine's own manifest
  declares ETL, so it is not installed for ESP32/RP2040 at all) and `-D ETL_NO_STL` stays, with
  the reason recorded in `platformio.ini` and `ARCHITECTURE.md` §2.
* **`ramps` RAM reports higher, not lower** — 3635 B → 4878 B at this phase. The bytes did not
  change: they were previously reserved from the heap at boot and the report never counted them.
  What changed is that they are now `.bss`, i.e. visible. Flash grew ~2.7 KB (the second virtual
  hop through `ITmcDriver` and the non-inlined forwarders).

Two vendor objects moved behind a HAL capability on the way, because a by-value member needs the
definition and `adapters/` must not name a vendor type: `hal::Tmc2209Stepper` (behind `ITmcDriver`,
which grew `testConnection`/`VACTUAL`/`shaft`) and `hal::TinyGpsReceiver` (behind
`hal::IGnssReceiver`, with `GpsFix` moved to `types/GpsFix.hpp`).

### ✅ Phase 15 — Framework isolation in `app/` and `adapters/` (G-isolation)

**Goal:** vendor headers (`<Arduino.h>`, chip HAL, board pins) appear only in `hal/`, the entry
shim, and the per-board composition root. `app/`, `core/`, `ports/`, `adapters/` are
framework-free — today `app/` has 9, `adapters/` 6 vendor includes. With Phase 12 in place this is
enforced by the **Arduino-free `native` build**, not by a lint script.

1. Move every platform call the app wiring makes behind a `ports/` or `hal/` interface; where the
   app currently touches a pin or a `Stream`, route it through the `hal/` backend selected at
   composition time.
2. The boot sequence (`AppBootstrap`, `BoardWiring`) loses its vendor includes by pushing them
   into the board composition root (Phase 16) and `hal/`.
3. `adapters/` vendor includes: `TinyGpsAdapter`/`Tmc2209Driver` already speak `hal::` interfaces
   for most I/O — close the remaining direct `Stream`/`HardwareSerial` uses through `ISerialPort`.
4. Add the host-safe adapters to `[env:native]` as they become framework-free, so the host build
   keeps proving the property.

**Gate:** `grep -rn '#include <Arduino.h>' src/app src/adapters` empty; `native` compiles every
inner layer without Arduino; all envs + `native` green.

**Outcome.** `adapters/` is completely Arduino-free: `yield()` became
`hal::ISystemClock::yield()` (so `ArduinoScheduler` → `adapters::SystemScheduler` over that
capability), `WifiControl` and `MeadeCommandAdapter` take their deadlines from a `ports::IClock`,
`MenuSurface` takes one for the splash pause and the three-second button wait, and
`MountExecutorTick` parks the status word inside `hal::CriticalSection` instead of calling
`noInterrupts()`/`interrupts()`. `Tmc2209Driver` and `TinyGpsAdapter` left `[env:native]`'s
exclusion list and gained forwarding tests.

**Deviation:** `<Arduino.h>`/`<WString.h>` remain in `app/` and in three `adapters/` headers.
`String` is the type the Meade wire protocol and the menu text are written in, and on the RP2040
core it *is* `arduino::String`, so a header that exposes one has to include the header that
declares it (and, on RP2040, `Arduino.h` must come first). De-`String`ing the presentation and
protocol layers is a behaviour-risk change with no architectural payoff, so the rule was drawn
where it buys the property instead: **`app/` and `adapters/` may name `<Arduino.h>`/`<WString.h>`
and no other vendor header**, which `scripts/check_layering.py` enforces and which `native` backs
up for everything else.

### ✅ Phase 16 — Thin entry, composition roots, config normalisation (G-entry, G-flags)

**Goal:** the object graph and its boot move out of `app/` into per-board composition roots, the
entry point becomes a thin shim, and configuration is normalised to typed constants read only by
the composition root.

1. Add a single config-normalisation header (the document's `include/oat_build_flags.hpp` pattern)
   that maps the build's `-D` flags into `oat::config` constexprs, and add `-I include` to the env
   flags (or set `include_dir`). Only the board composition root includes it. Move the existing
   `app::BoardPresence`/`app::ConfigBuilder` facts here or keep them as its only consumers.
2. Introduce `oat::board::system_init()` / `oat::board::system_tick()` as the two-function
   lifecycle. Split [`src/app/main.cpp`](src/app/main.cpp) into a thin entry shim
   (`setup()` → `oat::board::system_init()`, `loop()` → `oat::board::system_tick()`).
3. Move `app/BoardWiring.cpp`'s object graph into `boards/<board>/board_init.cpp` (one per board),
   keeping `boards/<board>/board_config.hpp` for constexpr pins/mechanics. `app/` retains only the
   agnostic state machines and their wiring interfaces.

**Gate:** the entry shim is the only file outside `hal/` that includes a vendor header; the entry
shim contains zero conditional directives (code review / one-line CI grep); all envs build; the
config-normalisation header compiles standalone on the host.

**Outcome (adapted).** `oat::board::system_init()`/`system_tick()` exist in
`src/board/BoardLifecycle.cpp`, and `src/app/main.cpp` is two calls with no conditional directive
(the `layering` CI job holds it to that). Configuration normalisation stays in
`app/BoardPresence.hpp` + `app/ConfigBuilder.hpp` — `BoardPresence` already *is* the typed-constant
header (a second one was written and removed as duplication), now documented as the single place
the `Configuration*.hpp` macros become C++ values.

**Not done, deliberately:** the per-board `boards/<board>/board_init.cpp` split. One composition
root already contains every board difference behind a single `#if` beside the wiring it selects,
and the boards differ in pin maps (`boards/<board>/pins_<board>.h`) and configuration
(`Configuration_local_<board>.hpp`), not in boot order. Eight near-identical 500-line copies would
be a maintenance cost with no behavioural gain. The gate's "only file outside `hal/` that includes
a vendor header" is therefore not met either — see the `String` exception recorded under Phase 15.

### ✅ Phase 17 — Lock-free RX ring buffer (G-ringbuffer)

**Goal:** the inbound RX path uses a deterministic, fixed-capacity, lock-free buffer.

1. Add `core::RingBuffer<uint8_t, 256>` (fixed-capacity, lock-free single-producer/single-consumer,
   `std::array`-backed, no ETL) and use it for inbound RX byte buffering behind `ISerialPort`.
2. Add host unit tests for wrap-around, full/empty handling and overflow behaviour.

**Gate:** `pio test -e native` green (including the new ring-buffer tests); all envs still build.

**Outcome.** `types::RingBuffer<T, Capacity>` (SPSC, one slot kept empty, `volatile` indices plus a
compiler barrier — no `__atomic_*`, because avr-gcc emits libatomic calls for the 16-bit forms) with
eight host tests, and `hal::RingBufferedSerialPort<Capacity>` that drains a port into one for the
serial-control path. Two deviations:

* the buffer lives in `types/`, not `core/`: the RX path that uses it is in `hal/` and `adapters/`,
  and neither may include `core/`;
* only the *command* port is buffered (256 B). The debug log port is write-only, so buffering it
  would cost 256 B of an 8 KB device for nothing. `ramps` reports 5178 B, `mksgenlv21` 6942 B.

### ✅ Phase 18 — Framework-independence invariant + documentation (G4)

**Goal:** make the framework-independence property permanent and visible. **No framework-specific
code is added.**

1. Add a short **"Framework independence"** section to [`ARCHITECTURE.md`](ARCHITECTURE.md)
   stating the principle and the acceptance criterion (swapping the OS/runtime or build system is
   bounded to the `oat-hal` library + entry shim + composition root + build files), and record that
   the document's example vocabulary is intentionally not adopted (§2 D1–D5).
2. Re-run the §5 matrix end-to-end as the final gate of the whole plan.

**Gate:** `ARCHITECTURE.md` documents the principle and the §2 decisions; the full §5 matrix is
green.

**Outcome.** `ARCHITECTURE.md` §9 "Framework independence" states the invariant, the table of what
lives where and who enforces it, the `String` exception, and that the document's example vocabulary
is not adopted. §5 gained the rules Phases 12–17 introduced (library graph, `oat::` nesting,
allocation, vendor isolation) and §2 the "nothing is allocated after boot" and "one namespace"
principles, plus the corrected `etl::` sentence. §3's layer table and the file tree now describe
`lib/oat-*`.

The §5 matrix was re-run as the final step: `native` 967 tests green, `ramps`, `mksgenlv21`,
`rp2040_skr_pico` build under `-Werror`, `scripts/check_layering.py` clean. `esp32`/`oaeboardv1`
failed locally on a `DRAM_ATTR`/`__COUNTER__` conflict in `BoardWiring.cpp` that was present at
`develop` too (the local espressif32 platform is newer than CI's) — untouched by that work, and
verified to fail identically in a pristine checkout of the base commit.

That conflict is fixed: current espressif32 defines `DRAM_ATTR`/`IRAM_ATTR` as
`section(".dram1." __COUNTER__)`, so applying them on both the `extern` declarations in
[`BoardWiring.hpp`](src/app/BoardWiring.hpp) and the definitions in
[`BoardWiring.cpp`](src/app/BoardWiring.cpp) made the two section names disagree and tripped
`-Werror=attributes`. The attributes now sit on the definitions only, which is what decides the
placement; `oaeboardv1` builds green and the ELF still puts the graph in `.dram0.data` and
`stepperControlTask` in `.iram0.text`.

---

## 4. Ordering rationale

- **12 first** — it replaces the Python check with the build system and changes every include
  path; nothing else should land on top of a moving directory layout.
- **13 before 14/15/16** so the namespace sweep lands while the tree is otherwise unchanged
  (smallest diff, easiest review).
- **14 (no `new`) before 16 (composition roots)** because the static-allocation rewrite is what
  makes the static composition-root pattern possible.
- **15 before 16** because the composition root is where the last vendor includes retreat to; you
  cannot move the graph out of `app/` until `app/` is framework-free.
- **17 before 18** so the invariance check verifies a tree whose buffers are final.
- **18 last** — pure verification/documentation with no downstream consumers.

---

## 5. Verification matrix

| Check | Command | Proves |
|-------|---------|--------|
| **All of the above** | `python scripts/check_layering.py -v` (the `layering` CI job) | the library graph, the `oat::` nesting, the allocation rule, the vendor-isolation rule and the entry-point rule |
| Dependency graph | `pio run` — PIO resolves each `library.json` dependency; `scripts/check_layering.py` compares every cross-layer include with the including library's declared dependencies | G2 |
| Framework isolation | `native` env compiles the inner libraries **without Arduino** — a vendor include is a compile error there, and the script forbids vendor headers in `app/`/`adapters/` | G4 |
| No dynamic allocation | `scripts/check_layering.py` (allocation rule: comments and literals stripped, `= delete` excluded) | G5 |
| No bare namespaces | `scripts/check_layering.py` (nesting rule) | G3 |
| Host tests | `pio test -e native` | behaviour preserved |
| Board builds | `pio run -e ramps -e mksgenlv21 -e rp2040_skr_pico` (existing boards only) | all boards compile under `-Werror` |
| Config sweep | `python matrix_build.py` | optional-axis/driver/display matrix still folds |
| Format | the repo clang-format v12 command, then `git diff --check` | style gate |

**Success** = every check above is green and the framework-independence invariant holds by
construction.

---

## 6. What is deliberately out of scope

- **Specific boards** named in the document (MKS TinyBee, BTT SKR Pro, RAMPS, …) — examples; no
  new board is added by this plan. Existing boards keep working.
- **The document's example vocabulary** (`IGpio`, `IUartBus`, `IStepper`, `Tmc2209Adapter`,
  `CelestialMath`, `Lx200Parser`, …) — examples; the current names stay (§2 D1–D5).
- **Specific migration targets** (Zephyr, ESP-IDF, a CMake-based firmware build) — examples; this
  plan adds no new framework or build system. The framework-independence property (Phase 15/18) is
  what makes any of them cheap later.
- **Toolchain flag changes** (C++17, `-fno-exceptions`, `-fno-rtti`, `-fno-threadsafe-statics`) —
  dropped from this revision; the current flags stay as they are.
- **A CMake/CTest host-test path** — dropped from this revision; host tests remain
  `pio test -e native`.
- The Meade LX200 wire protocol itself — frozen byte-for-byte (ARCHITECTURE.md rule 8).
- AVR `NEW_STEPPER_LIB` engine internals and the vendored `src/libs/` — treated as HAL backends.

---

## 7. Risks and mitigations

| Risk | Mitigation |
|------|------------|
| Library split changes every include path and risks a broken tree | Land alone (Phase 12); fix includes per library, then build each env as the gate |
| `oat::` rename is a huge mechanical diff | Land alone (Phase 13), scripted, with clang-format and a namespace-only `git diff` review |
| Static allocation changes object lifetimes (G5) | Objects that must outlive `main()` are file-scope `static`; construction order inside one TU is deterministic; keep inter-object init in `system_init()` |
| Purging vendor headers from `app/` breaks board-specific wiring | Phase 15+16 move that wiring to `boards/<board>/`, which *is* allowed to include vendor headers — the boundary moves, the code does not |
| Removing the Python check could weaken the layering guarantee | The library graph enforces it at compile time (stronger, not weaker); keep the native build Arduino-free so vendor isolation is a compile error too |
