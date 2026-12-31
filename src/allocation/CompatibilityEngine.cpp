#include "allocation/CompatibilityEngine.hpp"

#include "models/AircraftType.hpp"
#include "models/Stand.hpp"

CompatibilityResult CompatibilityEngine::check(
    const AircraftType& aircraft,
    const Stand& stand
) const
{
    if (!stand.allowsAircraftType(
            aircraft.getTypeCode()))
    {
        return {
            CompatibilityStatus::Incompatible,
            "Aircraft type is not allowed at this parking position"
        };
    }

    return {
        CompatibilityStatus::Compatible,
        "Aircraft type is allowed at this parking position"
    };
}