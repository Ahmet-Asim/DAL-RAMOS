#pragma once

#include <string>
#include <vector>

#include "graph/TaxiRoute.hpp"

struct FlightScheduleEntry
{
    std::string flightNumber;
    bool assigned = false;
    std::string standId;
    double cost = 0.0;
    bool routeValidated = false;
    std::vector<std::string> evidenceSources;
    std::string reason;

    TaxiRoute arrivalRoute;
    TaxiRoute departureRoute;
    std::optional<double> estimatedRoundTripMeters;
    std::string geometrySource;
};
