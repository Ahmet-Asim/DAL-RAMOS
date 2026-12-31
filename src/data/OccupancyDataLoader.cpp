#include "data/OccupancyDataLoader.hpp"

#include "allocation/StandOccupancy.hpp"
#include "models/TimePoint.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace
{
    TimePoint parseTime(const std::string& value)
    {
        const auto separator = value.find(':');

        if (separator == std::string::npos)
        {
            throw std::invalid_argument(
                "Invalid time: " + value
            );
        }

        const int hour =
            std::stoi(value.substr(0, separator));

        const int minute =
            std::stoi(value.substr(separator + 1));

        if (hour < 0 || hour > 23 ||
            minute < 0 || minute > 59)
        {
            throw std::invalid_argument(
                "Invalid time: " + value
            );
        }

        return TimePoint(hour, minute);
    }
}

void OccupancyDataLoader::load(
    const std::string& filename,
    StandOccupancy& occupancy
)
{
    std::ifstream file(filename);

    if (!file.is_open())
    {
        throw std::runtime_error(
            "Could not open occupancy file: " + filename
        );
    }

    std::string line;

    std::getline(file, line);

    while (std::getline(file, line))
    {
        if (line.empty())
        {
            continue;
        }

        std::stringstream stream(line);

        std::string standId;
        std::string flightNumber;
        std::string start;
        std::string end;

        std::getline(stream, standId, ',');
        std::getline(stream, flightNumber, ',');
        std::getline(stream, start, ',');
        std::getline(stream, end, ',');

        if (standId.empty() ||
            flightNumber.empty() ||
            start.empty() ||
            end.empty())
        {
            throw std::runtime_error(
                "Invalid occupancy row: " + line
            );
        }

        const bool reserved =
            occupancy.reserve(
                standId,
                flightNumber,
                parseTime(start),
                parseTime(end)
            );

        if (!reserved)
        {
            throw std::runtime_error(
                "Could not reserve stand from row: " + line
            );
        }
    }
}
