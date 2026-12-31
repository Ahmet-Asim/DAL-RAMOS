#include "simulation/FlightStateResolver.hpp"

FlightState FlightStateResolver::resolve(
    const Flight& flight,
    const TimePoint& now,
    int arrivalTaxiMinutes,
    int departureTaxiMinutes
)
{
    const int current =
        now.toMinutes();

    const int arrival =
        flight.getArrival().toMinutes();

    const int departure =
        flight.getDeparture().toMinutes();

    if (current < arrival)
    {
        return FlightState::SCHEDULED;
    }

    if (current == arrival)
    {
        return FlightState::ARRIVING;
    }

    if (current < arrival + arrivalTaxiMinutes)
    {
        return FlightState::TAXIING_TO_STAND;
    }

    if (current < departure - departureTaxiMinutes)
    {
        return FlightState::PARKED;
    }

    if (current < departure)
    {
        return FlightState::READY_FOR_DEPARTURE;
    }

    if (current < departure + departureTaxiMinutes)
    {
        return FlightState::TAXIING_TO_RUNWAY;
    }

    return FlightState::DEPARTED;
}
