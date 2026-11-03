#include "adapters/ButtonDebounce.hpp"

namespace oat
{
namespace adapters
{

ButtonDebounce::ButtonDebounce() : _raw(oat::types::Button::Invalid), _committed(oat::types::Button::None), _reported(oat::types::Button::None), _rawSince(0)
{
}

void ButtonDebounce::update(oat::types::Button raw, uint32_t nowMs)
{
    if (raw != _raw)
    {
        _raw      = raw;
        _rawSince = nowMs;
        return;
    }

    // The wrap is safe because both sides are unsigned and the interval is far below 2^32 ms.
    if ((nowMs - _rawSince) > kCommitMs)
    {
        _committed = raw;
    }
}

oat::types::Button ButtonDebounce::committed() const
{
    return _committed;
}

bool ButtonDebounce::changed(oat::types::Button *out)
{
    if (_committed == _reported)
    {
        return false;
    }

    _reported = _committed;
    if (out != nullptr)
    {
        *out = _committed;
    }
    return true;
}

}  // namespace adapters
}  // namespace oat
