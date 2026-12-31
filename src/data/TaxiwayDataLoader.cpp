#include "data/TaxiwayDataLoader.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace
{
    TaxiwayNodeType inferNodeType(
        const std::string& id
    )
    {
        if (id.rfind("RWY_", 0) == 0)
        {
            return TaxiwayNodeType::RunwayAccess;
        }

        if (id.rfind("APRON_", 0) == 0)
        {
            return TaxiwayNodeType::ApronAccess;
        }

        if (id.rfind("STAND_", 0) == 0)
        {
            return TaxiwayNodeType::StandAccess;
        }

        return TaxiwayNodeType::TaxiwayIntersection;
    }
}

TaxiwayGraph TaxiwayDataLoader::load(
    const std::string& filename
)
{
    std::ifstream file(filename);

    if (!file.is_open())
    {
        throw std::runtime_error(
            "Could not open taxiway file: " + filename
        );
    }

    TaxiwayGraph graph;

    std::string line;

    // CSV header
    std::getline(file, line);

    while (std::getline(file, line))
    {
        if (line.empty())
        {
            continue;
        }

        std::stringstream stream(line);

        std::string from;
        std::string to;
        std::string weight;
        std::string validatedText;
        std::string source;

        std::getline(stream, from, ',');
        std::getline(stream, to, ',');
        std::getline(stream, weight, ',');
        std::getline(stream, validatedText, ',');
        std::getline(stream, source, ',');

        if (from.empty() ||
            to.empty() ||
            weight.empty() ||
            validatedText.empty() ||
            source.empty())
        {
            throw std::runtime_error(
                "Invalid taxiway row: " + line
            );
        }

        const double cost =
            std::stod(weight);

        const bool validated =
            validatedText == "true";

        graph.addNode(
            from,
            inferNodeType(from)
        );

        graph.addNode(
            to,
            inferNodeType(to)
        );

        graph.addBidirectionalEdge(
            from,
            to,
            cost,
            validated,
            source
        );
    }

    return graph;
}
