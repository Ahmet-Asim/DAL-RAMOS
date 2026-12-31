#pragma once

#include <string>
#include <vector>
#include <unordered_set>

#include "simulation/FlightScheduleEntry.hpp"

class Flight;
class StandCatalogue;
class CompatibilityEngine;
class StandOccupancy;
class StandRoutingEngine;

struct GlobalOptimizationResult
{
    bool found = false;
    double totalCost = 0.0;

    std::vector<FlightScheduleEntry> schedule;
    std::optional<double> estimatedTotalDistanceMeters;
    bool geometryTieBreakUsed = false;
};

class GlobalStandOptimizer
{
public:
    GlobalOptimizationResult optimize(
        const std::vector<const Flight*>& flights,
        const StandCatalogue& catalogue,
        const CompatibilityEngine& compatibilityEngine,
        const StandOccupancy& occupancy,
        const StandRoutingEngine& routingEngine,
        const std::string& arrivalStartNode,
        const std::string& departureEndNode
    ) const;

    GlobalOptimizationResult optimize(
        const std::vector<const Flight*>& flights,
        const StandCatalogue& catalogue,
        const CompatibilityEngine& compatibilityEngine,
        const StandOccupancy& occupancy,
        const StandRoutingEngine& routingEngine,
        const std::string& arrivalStartNode,
        const std::string& departureEndNode,
        const std::unordered_set<std::string>& closedStands
    ) const;
};
