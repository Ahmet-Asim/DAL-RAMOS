#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <optional>
#include "models/GeoCoordinate.hpp"

#include "graph/TaxiwayEdge.hpp"
#include "graph/TaxiwayNode.hpp"

struct PathResult
{
    bool found;
    double totalCost;
    double totalDistanceMeters;
    bool validated;
    std::vector<std::string> path;
    std::vector<std::string> evidenceSources;
};

class TaxiwayGraph
{
public:
    struct Statistics
    {
        std::size_t nodeCount = 0;
        std::size_t directedEdgeCount = 0;
        std::size_t validatedEdgeCount = 0;
        std::size_t provisionalEdgeCount = 0;

        std::size_t aipRuleEdgeCount = 0;
        std::size_t estimatedGeometryEdgeCount = 0;
        std::size_t modelAssumptionEdgeCount = 0;
    };

    Statistics getStatistics() const;

    void addNode(
    const std::string& id,
    TaxiwayNodeType type,
    std::optional<GeoCoordinate> coordinate = std::nullopt
);

    void addDirectedEdge(
        const std::string& from,
        const std::string& to,
        double cost,
        bool validated = false,
        const std::string& source = "UNKNOWN",
        double distanceMeters = 0.0
    );

    void addBidirectionalEdge(
        const std::string& first,
        const std::string& second,
        double cost,
        bool validated = false,
        const std::string& source = "UNKNOWN",
        double distanceMeters = 0.0
    );

    void addGeometricBidirectionalEdge(
        const std::string& first,
        const std::string& second
    );

    bool blockDirectedEdge(
        const std::string& from,
        const std::string& to
    );

    bool unblockDirectedEdge(
        const std::string& from,
        const std::string& to
    );

    bool blockBidirectionalEdge(
        const std::string& first,
        const std::string& second
    );

    bool unblockBidirectionalEdge(
        const std::string& first,
        const std::string& second
    );

    PathResult shortestPath(
        const std::string& start,
        const std::string& goal
    ) const;

private:
    std::unordered_map<
        std::string,
        TaxiwayNode
    > nodes_;

    std::unordered_map<
        std::string,
        std::vector<TaxiwayEdge>
    > adjacency_;
};