# adapters/

Thin glue binding domain [`../ports/`](../../../oat-ports/src/ports/) to [`../hal/`](../../../oat-hal/src/hal/)
capabilities.

| Adapter | Port | Backed by |
|---------|------|-----------|
| `ArduinoClock` | `IClock` | `hal::ISystemClock` |
| `SystemScheduler` | `IScheduler` | `hal::ISystemClock::yield()` |
| `SerialLogger` | `ILogger` | `hal::ISerialPort` + `hal::ISystemClock` |
| `NullLogger` | `ILogger` | nothing — the null object for `DEBUG_NONE` builds |
| `EepromPersistentStore` | `IPersistentStore` | `hal::IEeprom` |
| `EepromSettingsFormat` | `IMountSettings` | `hal::IEeprom` via `IPersistentStore` |
| `StepperAxis` | `IStepperAxis` | `hal::IStepperMotor` |
| `Tmc2209Driver` | `IMotorDriver` | `hal::ITmcDriver` (`hal::Tmc2209Stepper`) |
| `NullMotorDriver` | `IMotorDriver` | nothing — the null object for non-UART drivers |
| `TinyGpsAdapter` | `IGps` | `hal::IGnssReceiver` (`hal::TinyGpsReceiver`) |
| `MeadeCommandAdapter` | `adapters::meade::IMeadeHandlers` | the parser in [`../adapters/meade/`](meade/) |
| `SerialTransport<Capacity>` | `ITransport` | `hal::ISerialPort` + `adapters::meade::CommandAssembler` |

Every adapter is a forwarder: the vendor library and the platform service it needs live in
`hal/`, which is the only layer that may name a chip header or a vendor type. That is why the
`native` env can compile this layer without an Arduino core — `Tmc2209Driver`, `TinyGpsAdapter`
and `SystemScheduler` used to need one and no longer do.
`scripts/check_layering.py` enforces the rule: `app/` and `adapters/` may name the Arduino
`String` (`<Arduino.h>`, `<WString.h>`, which carry the text type the wire protocol is written
in) and nothing else from outside.

What is host-tested in `unit_tests/test_adapters/` against the fakes in
[`../../../unit_tests/test_common/`](../../../unit_tests/test_common/): the clock, the logger,
the persistent store and settings format, `StepperAxis`, the null objects, the transports, the
Meade parser and the presentation helpers. The three that still need a board —
`MeadeCommandAdapter` (it is built by the composition root with the whole port set),
`WifiControl` (the radio) and `Ssd1306InfoDisplay` (the panel) — are compile-verified by the
board builds and excluded from `[env:native]`.

Not adapters, on purpose:

- There is no `WifiTransport`: the Wi-Fi TCP path is `SerialTransport<128>` over
  `adapters::TcpConnectionPort` around a `hal::ITcpConnection`, so both transports share one
  tested implementation. The UDP discovery responder stays in [`WifiControl.cpp`](WifiControl.cpp) —
  it answers a whole datagram, which is not a byte stream.
- `StepperAxis` is one adapter for every platform: the AVR difference (`run()`/`runSpeed()` are
  stubs, the engine steps from its own timer ISR) lives in the engine, not here.

No domain logic lives here — adapters translate, they don't decide.

See [ARCHITECTURE.md](../../../../ARCHITECTURE.md) for the layer rules.
