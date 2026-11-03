#include "adapters/DebouncedButtons.hpp"

namespace
{

static_assert(static_cast<uint8_t>(oat::hal::Button::None) == static_cast<uint8_t>(oat::types::Button::None), "the two key sets must agree");
static_assert(static_cast<uint8_t>(oat::hal::Button::Right) == static_cast<uint8_t>(oat::types::Button::Right), "the two key sets must agree");
static_assert(static_cast<uint8_t>(oat::hal::Button::Up) == static_cast<uint8_t>(oat::types::Button::Up), "the two key sets must agree");
static_assert(static_cast<uint8_t>(oat::hal::Button::Down) == static_cast<uint8_t>(oat::types::Button::Down), "the two key sets must agree");
static_assert(static_cast<uint8_t>(oat::hal::Button::Left) == static_cast<uint8_t>(oat::types::Button::Left), "the two key sets must agree");
static_assert(static_cast<uint8_t>(oat::hal::Button::Select) == static_cast<uint8_t>(oat::types::Button::Select), "the two key sets must agree");

}  // namespace

namespace oat
{
namespace adapters
{

DebouncedButtons::DebouncedButtons(oat::hal::IButtonMatrix &matrix, oat::ports::IClock &clock) : _matrix(matrix), _clock(clock)
{
}

oat::types::Button DebouncedButtons::pressed()
{
    poll();
    return _debounce.committed();
}

bool DebouncedButtons::keyChanged(oat::types::Button *out)
{
    poll();
    return _debounce.changed(out);
}

uint16_t DebouncedButtons::rawValue()
{
    return _matrix.rawValue();
}

void DebouncedButtons::poll()
{
    const oat::hal::Button raw = _matrix.pressed();
    _debounce.update(static_cast<oat::types::Button>(raw), _clock.now());
}

}  // namespace adapters
}  // namespace oat
