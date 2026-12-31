#include "data/WindDataLoader.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>

Wind WindDataLoader::load(
    const std::string& filename
)
{
    std::ifstream file(filename);

    if (!file.is_open())
    {
        throw std::runtime_error(
            "Could not open weather file: " + filename
        );
    }

    std::string line;

    if (!std::getline(file, line))
    {
        throw std::runtime_error(
            "Weather file is empty"
        );
    }

    if (!std::getline(file, line))
    {
        throw std::runtime_error(
            "Weather file has no data row"
        );
    }

    std::stringstream stream(line);

    std::string direction;
    std::string speed;

    std::getline(stream, direction, ',');
    std::getline(stream, speed, ',');

    if (direction.empty() || speed.empty())
    {
        throw std::runtime_error(
            "Invalid weather row: " + line
        );
    }

    const double directionDegrees =
        std::stod(direction);

    const double speedKnots =
        std::stod(speed);

    if (directionDegrees < 0.0 ||
        directionDegrees >= 360.0)
    {
        throw std::runtime_error(
            "Invalid wind direction"
        );
    }

    if (speedKnots < 0.0)
    {
        throw std::runtime_error(
            "Invalid wind speed"
        );
    }

    return Wind(
        directionDegrees,
        speedKnots
    );
}
