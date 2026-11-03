#pragma once

namespace oat
{
namespace board
{

/// The two-function lifecycle the entry point talks to.
///
/// `setup()` calls `system_init()` and `loop()` calls `system_tick()`; nothing else crosses the
/// boundary in either direction. Everything a board needs to decide — which panel, which sensors,
/// which driver wiring, which boot sequence — is made on this side of it, so the sketch stays two
/// lines and can never drift back into a board-specific boot.
void system_init();

/// One iteration of the main loop: the menu, the serial command path, the Wi-Fi path, the mount
/// tick and the status panel, in the order the board builds them.
void system_tick();

}  // namespace board
}  // namespace oat
