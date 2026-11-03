// Entry point. Start the system, then tick it: the object graph, the boot sequence and the loop
// all live behind `oat::board::system_init()`/`system_tick()`. This file is deliberately nothing
// but the two Arduino hooks, and it carries no conditional directive at all.
//
// `<Arduino.h>` is not optional: it declares `setup`/`loop` with C linkage, so without it the
// definitions below would be mangled as C++ and the framework's `main()` would never call them.

#include "hal/WarningGuard.hpp"

PUSH_NO_WARNINGS
#include <Arduino.h>
POP_NO_WARNINGS

#include "board/BoardLifecycle.hpp"

void setup()
{
    oat::board::system_init();
}

void loop()
{
    oat::board::system_tick();
}
