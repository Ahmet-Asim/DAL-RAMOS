#include "allocation/CandidateStandEngine.hpp"

#include "allocation/CompatibilityEngine.hpp"
#include "allocation/StandCatalogue.hpp"
#include "allocation/StandOccupancy.hpp"

#include "models/Aircraft.hpp"
#include "models/AircraftType.hpp"
#include "models/Flight.hpp"
#include "models/Stand.hpp"

std::vector<const Stand*>
CandidateStandEngine::findCandidates(
    const Flight& flight,
    const StandCatalogue& catalogue,
    const CompatibilityEngine& compatibilityEngine,
    const StandOccupancy& occupancy
) const
{
    std::vector<const Stand*> candidates;

    for (const auto& stand : catalogue.getStands())
    {
        auto compatibility =
            compatibilityEngine.check(
                flight.getAircraft().getType(),
                stand
            );

        if (compatibility.status ==
            CompatibilityStatus::Incompatible)
        {
            continue;
        }

        if (!occupancy.isAvailable(
                stand.getId(),
                flight.getArrival(),
                flight.getDeparture()))
        {
            continue;
        }

        candidates.push_back(&stand);
    }

    return candidates;
}