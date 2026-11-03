#pragma once

#include "hal/IGnssReceiver.hpp"
#include "ports/IGps.hpp"

namespace oat
{
namespace adapters
{

/// `ports::IGps` over a `hal::IGnssReceiver`.
///
/// The only consumer today is the HA/GPS menu, so the port is deliberately small: pump the
/// receiver, then read the flattened fix. The decoding itself is a HAL capability, which is what
/// keeps this adapter free of the receiver library.
class TinyGpsAdapter final : public oat::ports::IGps
{
  public:
    /// The receiver is built by the composition root and lives as long as the mount does.
    explicit TinyGpsAdapter(oat::hal::IGnssReceiver &receiver);

    bool begin() override;

    void poll() override;

    bool hasLocation() override;

    oat::types::GpsFix fix() override;

  private:
    oat::hal::IGnssReceiver &_receiver;
};

}  // namespace adapters
}  // namespace oat
