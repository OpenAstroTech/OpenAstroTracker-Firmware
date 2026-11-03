#include "RelativeMove.hpp"

namespace oat
{
namespace core
{

RelativeMovePlan planRelativeMove(oat::ports::StepperAxis axis, long steps, bool tracking)
{
    RelativeMovePlan plan;

    switch (axis)
    {
        case oat::ports::RA_AND_DEC_STEPS:
            // Rejected: one axis per request.
            break;

        case oat::ports::RA_STEPS:
            plan.accepted       = true;
            plan.stopTracking   = steps != 0 && tracking;
            plan.entersSlewMode = true;
            break;

        case oat::ports::DEC_STEPS:
            plan.accepted       = true;
            plan.entersSlewMode = true;
            break;

        case oat::ports::AZIMUTH_STEPS:
        case oat::ports::ALTITUDE_STEPS:
        case oat::ports::FOCUS_STEPS:
            plan.accepted = true;
            break;
    }

    return plan;
}

}  // namespace core
}  // namespace oat
