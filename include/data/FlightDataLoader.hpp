#pragma once

#include <string>

#include "simulation/FlightScenario.hpp"

class FlightDataLoader
{
public:
    static FlightScenario load(
        const std::string& flightFile,
        const std::string& aircraftTypeFile
    );
};
