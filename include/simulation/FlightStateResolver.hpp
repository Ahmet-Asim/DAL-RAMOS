#pragma once

#include "models/Flight.hpp"
#include "models/TimePoint.hpp"
#include "simulation/FlightState.hpp"

class FlightStateResolver
{
public:
    static FlightState resolve(
        const Flight& flight,
        const TimePoint& now,
        int arrivalTaxiMinutes = 5,
        int departureTaxiMinutes = 5
    );
};
