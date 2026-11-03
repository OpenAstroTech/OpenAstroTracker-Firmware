#pragma once

#include <stdint.h>

#include "app/ui/MenuScreen.hpp"
#include "ports/IDisplay.hpp"
#include "ports/IMountOptionalAxes.hpp"

namespace oat
{
namespace app
{

/// The focuser screen: one highlighted row, then a rate row with a continuous move on UP/DOWN.
///
/// The two states are the legacy ones — "Focus Adjust" is a one-choice menu, and the rate row is
/// where the focuser actually moves — so a press on SELECT walks between them.
class FocusMenu
{
  public:
    /// Puts the screen back on its first row, as selecting the menu item always did.
    void enter();

    MenuKeyResult handleKey(const MenuKeyInput &input, oat::ports::IMountOptionalAxes &axes);

    void render(const oat::ports::IMountOptionalAxes &axes, oat::ports::IDisplay &display) const;

  private:
    enum class State : uint8_t
    {
        Highlight,
        Adjust,
    };

    /// The legacy screen initialised its globals in place, so a fresh screen starts on the first
    /// row and at rate 4 — the same values `enter()` restores.
    State _state       = State::Highlight;
    uint8_t _rateIndex = 3;
};

}  // namespace app
}  // namespace oat
