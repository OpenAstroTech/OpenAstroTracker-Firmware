#pragma once

#include "ports/IScheduler.hpp"

namespace oat
{
namespace adapters
{

/// `ports::IScheduler` over the Arduino `yield()`.
class ArduinoScheduler final : public oat::ports::IScheduler
{
  public:
    void yield() override;
};

}  // namespace adapters
}  // namespace oat
