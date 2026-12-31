#include "data/RunwayAccessDataLoader.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>

std::vector<RunwayAccessPoint>
RunwayAccessDataLoader::load(
    const std::string& filename
)
{
    std::ifstream file(filename);

    if (!file.is_open())
    {
        throw std::runtime_error(
            "Could not open runway access file: " +
            filename
        );
    }

    std::vector<RunwayAccessPoint> result;
    std::string line;

    std::getline(file, line);

    while (std::getline(file, line))
    {
        if (line.empty())
        {
            continue;
        }

        std::stringstream stream(line);

        std::string runway;
        std::string operation;
        std::string taxiNode;
        std::string validated;

        std::getline(stream, runway, ',');
        std::getline(stream, operation, ',');
        std::getline(stream, taxiNode, ',');
        std::getline(stream, validated, ',');

        if (runway.empty() ||
            operation.empty() ||
            taxiNode.empty())
        {
            throw std::runtime_error(
                "Invalid runway access row: " + line
            );
        }

        result.push_back({
            runway,
            operation,
            taxiNode,
            validated == "true"
        });
    }

    return result;
}
