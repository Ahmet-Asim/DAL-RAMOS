#pragma once

#include <vector>

class Flight;
class Stand;
class StandCatalogue;
class CompatibilityEngine;
class StandOccupancy;

class CandidateStandEngine
{
public:
    std::vector<const Stand*> findCandidates(
        const Flight& flight,
        const StandCatalogue& catalogue,
        const CompatibilityEngine& compatibilityEngine,
        const StandOccupancy& occupancy
    ) const;
};