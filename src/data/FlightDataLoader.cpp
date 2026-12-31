#include "data/FlightDataLoader.hpp"

#include "data/AircraftTypeCatalog.hpp"

#include "models/Aircraft.hpp"
#include "models/AircraftType.hpp"
#include "models/Flight.hpp"
#include "models/TimePoint.hpp"

#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    TimePoint parseTime(
        const std::string& value
    )
    {
        const auto separator =
            value.find(':');

        if (separator == std::string::npos)
        {
            throw std::invalid_argument(
                "Invalid time: " + value
            );
        }

        const int hour =
            std::stoi(
                value.substr(0, separator)
            );

        const int minute =
            std::stoi(
                value.substr(separator + 1)
            );

        if (hour < 0 || hour > 23 ||
            minute < 0 || minute > 59)
        {
            throw std::invalid_argument(
                "Invalid time: " + value
            );
        }

        return TimePoint(hour, minute);
    }

    std::vector<std::string>
    splitCsvLine(
        const std::string& line
    )
    {
        std::vector<std::string> fields;
        std::stringstream stream(line);
        std::string field;

        while (std::getline(stream, field, ','))
        {
            fields.push_back(field);
        }

        return fields;
    }
}

FlightScenario FlightDataLoader::load(
    const std::string& flightFile,
    const std::string& aircraftTypeFile
)
{
    const AircraftTypeCatalog catalog =
        AircraftTypeCatalog::load(
            aircraftTypeFile
        );

    std::ifstream file(flightFile);

    if (!file.is_open())
    {
        throw std::runtime_error(
            "Could not open flight file: " + flightFile
        );
    }

    FlightScenario scenario;

    std::string line;

    if (!std::getline(file, line))
    {
        return scenario;
    }

    while (std::getline(file, line))
    {
        if (line.empty())
        {
            continue;
        }

        const auto fields =
            splitCsvLine(line);

        if (fields.size() != 6)
        {
            throw std::runtime_error(
                "Invalid CSV row: " + line
            );
        }

        const std::string& flightNumber = fields[0];
        const std::string& airline = fields[1];
        const std::string& registration = fields[2];
        const std::string& typeCode = fields[3];

        const AircraftType* sourceType =
            catalog.find(typeCode);

        if (sourceType == nullptr)
        {
            throw std::runtime_error(
                "Unknown aircraft type: " + typeCode
            );
        }

        const TimePoint arrival =
            parseTime(fields[4]);

        const TimePoint departure =
            parseTime(fields[5]);

        auto aircraftType =
            std::make_unique<AircraftType>(
                *sourceType
            );

        auto aircraft =
            std::make_unique<Aircraft>(
                registration,
                *aircraftType
            );

        auto flight =
            std::make_unique<Flight>(
                flightNumber,
                airline,
                *aircraft,
                arrival,
                departure
            );

        scenario.addOwnedFlight(
            std::move(aircraftType),
            std::move(aircraft),
            std::move(flight)
        );
    }

    return scenario;
}
