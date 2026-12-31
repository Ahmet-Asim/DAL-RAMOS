#pragma once

#include "graph/TaxiRoute.hpp"
#include "graph/TaxiwayGraph.hpp"

#include <string>

class TaxiRouteEngine
{
public:
    explicit TaxiRouteEngine(
        const TaxiwayGraph& graph
    );

    TaxiRoute calculate(
        const std::string& startNode,
        const std::string& endNode
    ) const;

private:
    const TaxiwayGraph& graph_;
};
