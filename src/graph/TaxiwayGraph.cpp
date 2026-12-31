#include "graph/TaxiwayGraph.hpp"
#include "utils/GeoDistance.hpp"

#include <algorithm>
#include <functional>
#include <limits>
#include <queue>
#include <stdexcept>

void TaxiwayGraph::addNode(
    const std::string& id,
    TaxiwayNodeType type,
    std::optional<GeoCoordinate> coordinate
)
{
    nodes_[id] = TaxiwayNode{
        id,
        type,
        coordinate
    };

    adjacency_[id];
}

void TaxiwayGraph::addDirectedEdge(
    const std::string& from,
    const std::string& to,
    double cost,
    bool validated,
    const std::string& source,
    double distanceMeters
)
{
    if (!nodes_.contains(from))
    {
        throw std::invalid_argument(
            "Source node does not exist: " + from
        );
    }

    if (!nodes_.contains(to))
    {
        throw std::invalid_argument(
            "Destination node does not exist: " + to
        );
    }

    if (cost < 0.0)
    {
        throw std::invalid_argument(
            "Edge cost cannot be negative"
        );
    }

    adjacency_[from].push_back(
        TaxiwayEdge{
            to,
            cost,
            distanceMeters,
            validated,
            false,
            source
        }
    );
}

void TaxiwayGraph::addBidirectionalEdge(
    const std::string& first,
    const std::string& second,
    double cost,
    bool validated,
    const std::string& source,
    double distanceMeters
)
{
    addDirectedEdge(
        first,
        second,
        cost,
        validated,
        source,
        distanceMeters
    );

    addDirectedEdge(
        second,
        first,
        cost,
        validated,
        source,
        distanceMeters
    );
}

TaxiwayGraph::Statistics
TaxiwayGraph::getStatistics() const
{
    Statistics stats;

    stats.nodeCount = nodes_.size();

    for (const auto& [from, edges] : adjacency_)
    {
        (void)from;

        stats.directedEdgeCount += edges.size();

        for (const auto& edge : edges)
        {
            if (edge.validated)
            {
                ++stats.validatedEdgeCount;
            }
            else
            {
                ++stats.provisionalEdgeCount;
            }

            if (edge.source == "AIP_TRAFFIC_RULE")
            {
                ++stats.aipRuleEdgeCount;
            }
            else if (edge.source == "ESTIMATED_GEOMETRY")
            {
                ++stats.estimatedGeometryEdgeCount;
            }
            else if (edge.source == "MODEL_ASSUMPTION")
            {
                ++stats.modelAssumptionEdgeCount;
            }
        }
    }

    return stats;
}

void TaxiwayGraph::addGeometricBidirectionalEdge(
    const std::string& first,
    const std::string& second
)
{
    const auto firstIt = nodes_.find(first);
    const auto secondIt = nodes_.find(second);

    if (firstIt == nodes_.end() ||
        secondIt == nodes_.end())
    {
        throw std::invalid_argument(
            "Cannot create geometric edge: node does not exist"
        );
    }

    if (!firstIt->second.coordinate.has_value() ||
        !secondIt->second.coordinate.has_value())
    {
        throw std::invalid_argument(
            "Cannot create geometric edge: coordinate missing"
        );
    }

    const double distance =
        GeoDistance::haversineMeters(
            firstIt->second.coordinate.value(),
            secondIt->second.coordinate.value()
        );

    addBidirectionalEdge(
        first,
        second,
        distance,
        false,
        "GEOMETRIC_COORDINATES",
        distance
    );
}

PathResult TaxiwayGraph::shortestPath(
    const std::string& start,
    const std::string& goal
) const
{
    if (!nodes_.contains(start) ||
        !nodes_.contains(goal))
    {
        return {
            false,
            0.0,
            0.0,
            false,
            {},
            {}
        };
    }

    const double infinity =
        std::numeric_limits<double>::infinity();

    std::unordered_map<std::string, double> distance;
    std::unordered_map<std::string, double> physicalDistance;
    std::unordered_map<std::string, std::string> previous;
    std::unordered_map<std::string, bool> validatedPath;
    std::unordered_map<std::string, std::string> previousSource;

    for (const auto& [id, node] : nodes_)
    {
        distance[id] = infinity;
        physicalDistance[id] = infinity;
        validatedPath[id] = true;
    }

    using QueueEntry =
        std::pair<double, std::string>;

    std::priority_queue<
        QueueEntry,
        std::vector<QueueEntry>,
        std::greater<>
    > queue;

    distance[start] = 0.0;
    physicalDistance[start] = 0.0;
    validatedPath[start] = true;

    queue.push({0.0, start});

    while (!queue.empty())
    {
        const auto [currentCost, currentNode] =
            queue.top();

        queue.pop();

        if (currentCost > distance[currentNode])
        {
            continue;
        }

        if (currentNode == goal)
        {
            break;
        }

        for (const auto& edge :
             adjacency_.at(currentNode))
        {
            if (edge.blocked)
            {
                continue;
            }

            const double newCost =
                currentCost + edge.cost;

            const double newPhysicalDistance =
                physicalDistance[currentNode] +
                edge.distanceMeters;

            const bool newValidated =
                validatedPath[currentNode] &&
                edge.validated;

            if (newCost < distance[edge.to])
            {
                distance[edge.to] = newCost;
                physicalDistance[edge.to] =
                    newPhysicalDistance;
                previous[edge.to] = currentNode;
                validatedPath[edge.to] = newValidated;
                previousSource[edge.to] = edge.source;

                queue.push({
                    newCost,
                    edge.to
                });
            }
        }
    }

    if (distance[goal] == infinity)
    {
        return {
            false,
            0.0,
            0.0,
            false,
            {},
            {}
        };
    }

    std::vector<std::string> path;
    std::vector<std::string> evidenceSources;

    std::string current = goal;

    while (current != start)
    {
        path.push_back(current);

        const auto sourceIt =
            previousSource.find(current);

        if (sourceIt != previousSource.end())
        {
            if (std::find(
                    evidenceSources.begin(),
                    evidenceSources.end(),
                    sourceIt->second
                ) == evidenceSources.end())
            {
                evidenceSources.push_back(
                    sourceIt->second
                );
            }
        }

        current = previous.at(current);
    }

    path.push_back(start);

    std::reverse(
        path.begin(),
        path.end()
    );

    std::reverse(
        evidenceSources.begin(),
        evidenceSources.end()
    );

    return {
        true,
        distance[goal],
        physicalDistance[goal],
        validatedPath[goal],
        path,
        evidenceSources
    };
}

bool TaxiwayGraph::blockDirectedEdge(
    const std::string& from,
    const std::string& to
)
{
    auto it = adjacency_.find(from);

    if (it == adjacency_.end())
    {
        return false;
    }

    for (auto& edge : it->second)
    {
        if (edge.to == to)
        {
            if (edge.blocked)
            {
                return false;
            }

            edge.blocked = true;
            return true;
        }
    }

    return false;
}

bool TaxiwayGraph::unblockDirectedEdge(
    const std::string& from,
    const std::string& to
)
{
    auto it = adjacency_.find(from);

    if (it == adjacency_.end())
    {
        return false;
    }

    for (auto& edge : it->second)
    {
        if (edge.to == to)
        {
            if (!edge.blocked)
            {
                return false;
            }

            edge.blocked = false;
            return true;
        }
    }

    return false;
}

bool TaxiwayGraph::blockBidirectionalEdge(
    const std::string& first,
    const std::string& second
)
{
    const bool forward =
        blockDirectedEdge(first, second);

    const bool backward =
        blockDirectedEdge(second, first);

    return forward || backward;
}

bool TaxiwayGraph::unblockBidirectionalEdge(
    const std::string& first,
    const std::string& second
)
{
    const bool forward =
        unblockDirectedEdge(first, second);

    const bool backward =
        unblockDirectedEdge(second, first);

    return forward || backward;
}
