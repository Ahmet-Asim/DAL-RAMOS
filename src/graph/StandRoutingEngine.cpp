#include "graph/StandRoutingEngine.hpp"

#include "data/TaxiwayGeometryCatalogue.hpp"
#include "graph/TaxiRouteEngine.hpp"
#include "models/Stand.hpp"

#include <algorithm>

namespace
{
    void attachGeometry(TaxiRoute& route, const TaxiwayGeometryDistance* geometry)
    {
        if (!route.found || geometry == nullptr)
        {
            return;
        }

        // This catalogue describes only the RWY_F visual corridor. A stand ID
        // alone is insufficient evidence for another runway access or detour.
        std::vector<std::string> expected;
        if (geometry->group == "A1")
        {
            expected = {"RWY_F", "F_B1", "F_A1", "APRON_A1",
                        "STAND_" + geometry->standId};
        }
        else if (geometry->group == "B1")
        {
            expected = {"RWY_F", "F_B1", "APRON_B1",
                        "STAND_" + geometry->standId};
        }
        else
        {
            return;
        }

        bool matches = route.nodes == expected;
        std::reverse(expected.begin(), expected.end());
        matches = matches || route.nodes == expected;
        if (matches)
        {
            route.estimatedPhysicalDistanceMeters = geometry->oneWayMeters;
            route.geometrySource = geometry->source;
            route.geometryValidated = geometry->validated;
        }
    }
}

StandRoutingEngine::StandRoutingEngine(
    const TaxiRouteEngine& routeEngine,
    const TaxiwayGeometryCatalogue* geometryCatalogue
)
    : routeEngine_(routeEngine), geometryCatalogue_(geometryCatalogue)
{
}

std::vector<StandRouteCandidate>
StandRoutingEngine::evaluate(
    const std::vector<const Stand*>& candidates,
    const std::string& startNode
) const
{
    std::vector<StandRouteCandidate> results;
    for (const Stand* stand : candidates)
    {
        TaxiRoute route = routeEngine_.calculate(startNode, "STAND_" + stand->getId());
        if (!route.found)
        {
            continue;
        }
        attachGeometry(route, geometryCatalogue_ ?
            geometryCatalogue_->find(stand->getId()) : nullptr);

        StandRouteCandidate candidate;
        candidate.standId = stand->getId();
        candidate.route = route;
        candidate.arrivalRoute = route;
        candidate.totalCost = route.cost;
        candidate.geometrySource = route.geometrySource;
        results.push_back(std::move(candidate));
    }

    const bool completeGeometry = std::all_of(
        results.begin(), results.end(), [](const auto& candidate)
        { return candidate.route.estimatedPhysicalDistanceMeters.has_value(); }
    );
    std::sort(results.begin(), results.end(),
        [completeGeometry](const auto& first, const auto& second)
        {
            if (first.route.cost != second.route.cost)
            {
                return first.route.cost < second.route.cost;
            }
            if (completeGeometry && first.route.estimatedPhysicalDistanceMeters !=
                                    second.route.estimatedPhysicalDistanceMeters)
            {
                return first.route.estimatedPhysicalDistanceMeters <
                       second.route.estimatedPhysicalDistanceMeters;
            }
            return first.standId < second.standId;
        }
    );
    return results;
}

std::vector<StandRouteCandidate>
StandRoutingEngine::evaluateRoundTrip(
    const std::vector<const Stand*>& candidates,
    const std::string& arrivalStartNode,
    const std::string& departureEndNode
) const
{
    std::vector<StandRouteCandidate> results;
    for (const Stand* stand : candidates)
    {
        const std::string standNode = "STAND_" + stand->getId();
        TaxiRoute arrival = routeEngine_.calculate(arrivalStartNode, standNode);
        TaxiRoute departure = routeEngine_.calculate(standNode, departureEndNode);
        if (!arrival.found || !departure.found)
        {
            continue;
        }

        const auto* geometry = geometryCatalogue_ ?
            geometryCatalogue_->find(stand->getId()) : nullptr;
        attachGeometry(arrival, geometry);
        attachGeometry(departure, geometry);

        StandRouteCandidate candidate;
        candidate.standId = stand->getId();
        candidate.route = arrival;
        candidate.arrivalRoute = arrival;
        candidate.departureRoute = departure;
        candidate.totalCost = arrival.cost + departure.cost;
        if (arrival.estimatedPhysicalDistanceMeters &&
            departure.estimatedPhysicalDistanceMeters)
        {
            // Keep the published rounded round-trip total; the two independently
            // rounded leg estimates can sum to a value that differs by 0.01 m.
            candidate.estimatedRoundTripMeters = geometry->roundTripMeters;
            candidate.geometrySource = geometry->source;
        }
        results.push_back(std::move(candidate));
    }

    const bool completeGeometry = std::all_of(
        results.begin(), results.end(), [](const auto& candidate)
        { return candidate.estimatedRoundTripMeters.has_value(); }
    );
    std::sort(results.begin(), results.end(),
        [completeGeometry](const auto& first, const auto& second)
        {
            if (first.totalCost != second.totalCost)
            {
                return first.totalCost < second.totalCost;
            }
            if (completeGeometry && first.estimatedRoundTripMeters !=
                                    second.estimatedRoundTripMeters)
            {
                return first.estimatedRoundTripMeters < second.estimatedRoundTripMeters;
            }
            return first.standId < second.standId;
        }
    );
    return results;
}
