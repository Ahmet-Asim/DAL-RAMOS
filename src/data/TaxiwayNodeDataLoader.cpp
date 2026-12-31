#include "data/TaxiwayNodeDataLoader.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>

std::vector<TaxiwayNodeData>
TaxiwayNodeDataLoader::load(
    const std::string& filename
)
{
    std::ifstream file(filename);

    if (!file.is_open())
    {
        throw std::runtime_error(
            "Could not open taxiway node file: " +
            filename
        );
    }

    std::vector<TaxiwayNodeData> result;
    std::string line;

    std::getline(file, line);

    while (std::getline(file, line))
    {
        if (line.empty())
        {
            continue;
        }

        std::stringstream stream(line);

        std::string id;
        std::string type;
        std::string latitude;
        std::string longitude;
        std::string validated;
        std::string source;

        std::getline(stream, id, ',');
        std::getline(stream, type, ',');
        std::getline(stream, latitude, ',');
        std::getline(stream, longitude, ',');
        std::getline(stream, validated, ',');
        std::getline(stream, source, ',');

        if (id.empty() ||
            type.empty() ||
            latitude.empty() ||
            longitude.empty() ||
            validated.empty() ||
            source.empty())
        {
            throw std::runtime_error(
                "Invalid taxiway node row: " +
                line
            );
        }

        const double lat =
            std::stod(latitude);

        const double lon =
            std::stod(longitude);

        if (lat < -90.0 || lat > 90.0 ||
            lon < -180.0 || lon > 180.0)
        {
            throw std::runtime_error(
                "Invalid taxiway node coordinates: " +
                line
            );
        }

        if (lat == 0.0 && lon == 0.0)
        {
            throw std::runtime_error(
                "Placeholder taxiway coordinates: " +
                line
            );
        }

        result.push_back({
            id,
            type,
            lat,
            lon,
            validated == "true",
            source
        });
    }

    return result;
}
