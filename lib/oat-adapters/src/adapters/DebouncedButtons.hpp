#pragma once

#include "adapters/ButtonDebounce.hpp"
#include "hal/IButtonMatrix.hpp"
#include "ports/IButtons.hpp"
#include "ports/IClock.hpp"

namespace oat
{
namespace adapters
{

/// `ports::IButtons` over any button matrix.
///
/// The matrix reports what is held; this decides when it counts. The mapping from `hal::Button` to
/// `types::Button` is a cast because the two enumerations describe the same five keys in the same
/// order, which `static_assert`s below keep true.
class DebouncedButtons final : public oat::ports::IButtons
{
  public:
    DebouncedButtons(oat::hal::IButtonMatrix &matrix, oat::ports::IClock &clock);

    oat::types::Button pressed() override;

    bool keyChanged(oat::types::Button *out) override;

    uint16_t rawValue() override;

  private:
    void poll();

    oat::hal::IButtonMatrix &_matrix;
    oat::ports::IClock &_clock;
    oat::adapters::ButtonDebounce _debounce;
};

}  // namespace adapters
}  // namespace oat
