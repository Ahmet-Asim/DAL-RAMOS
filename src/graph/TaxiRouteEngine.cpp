#include "graph/TaxiRouteEngine.hpp"

TaxiRouteEngine::TaxiRouteEngine(
    const TaxiwayGraph& graph
)
    : graph_(graph)
{
}

TaxiRoute TaxiRouteEngine::calculate(
    const std::string& startNode,
    const std::string& endNode
) const
{
    const auto result =
        graph_.shortestPath(
            startNode,
            endNode
        );

    return {
        result.found,
        result.validated,
        result.totalCost,
        result.totalDistanceMeters,
        result.path,
        result.evidenceSources
    };
}
