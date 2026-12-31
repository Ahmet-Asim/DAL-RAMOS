#include "data/DalamanTaxiwayData.hpp"

#include "data/TaxiwayDataLoader.hpp"
#include "data/TaxiwayNodeDataLoader.hpp"

#include "models/GeoCoordinate.hpp"

#include <stdexcept>
#include <string>

namespace
{
    TaxiwayNodeType parseNodeType(
        const std::string& type
    )
    {
        if (type == "RunwayAccess")
        {
            return TaxiwayNodeType::RunwayAccess;
        }

        if (type == "TaxiwayIntersection")
        {
            return TaxiwayNodeType::TaxiwayIntersection;
        }

        if (type == "ApronAccess")
        {
            return TaxiwayNodeType::ApronAccess;
        }

        if (type == "StandAccess")
        {
            return TaxiwayNodeType::StandAccess;
        }

        throw std::invalid_argument(
            "Unknown taxiway node type: " + type
        );
    }
}

TaxiwayGraph DalamanTaxiwayData::create()
{
    TaxiwayGraph graph =
        TaxiwayDataLoader::load(
            "data/airport/taxi/edges.csv"
        );

    const auto nodes =
        TaxiwayNodeDataLoader::load(
            "data/airport/taxi/nodes.csv"
        );

    for (const auto& node : nodes)
    {
        graph.addNode(
            node.id,
            parseNodeType(node.type),
            GeoCoordinate{
                node.latitude,
                node.longitude
            }
        );
    }

    return graph;
}
