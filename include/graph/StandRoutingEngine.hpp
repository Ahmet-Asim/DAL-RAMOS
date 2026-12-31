#pragma once

#include <string>
#include <vector>

#include "graph/TaxiRoute.hpp"

class Stand;
class TaxiRouteEngine;
class TaxiwayGeometryCatalogue;

struct StandRouteCandidate
{
    std::string standId;

    // Backward-compatible one-way route.
    TaxiRoute route;

    // Round-trip routes.
    TaxiRoute arrivalRoute;
    TaxiRoute departureRoute;

    double totalCost = 0.0;
    std::optional<double> estimatedRoundTripMeters;
    std::string geometrySource;
};

class StandRoutingEngine
{
public:
    explicit StandRoutingEngine(
        const TaxiRouteEngine& routeEngine,
        const TaxiwayGeometryCatalogue* geometryCatalogue = nullptr
    );

    std::vector<StandRouteCandidate> evaluate(
        const std::vector<const Stand*>& candidates,
        const std::string& startNode
    ) const;

    std::vector<StandRouteCandidate> evaluateRoundTrip(
        const std::vector<const Stand*>& candidates,
        const std::string& arrivalStartNode,
        const std::string& departureEndNode
    ) const;

private:
    const TaxiRouteEngine& routeEngine_;
    const TaxiwayGeometryCatalogue* geometryCatalogue_;
};
