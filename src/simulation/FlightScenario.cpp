#include "simulation/FlightScenario.hpp"

#include "models/Aircraft.hpp"
#include "models/AircraftType.hpp"
#include "models/Flight.hpp"

void FlightScenario::addFlight(
    const Flight& flight
)
{
    flights_.push_back(&flight);
}

void FlightScenario::addOwnedFlight(
    std::unique_ptr<AircraftType> aircraftType,
    std::unique_ptr<Aircraft> aircraft,
    std::unique_ptr<Flight> flight
)
{
    flights_.push_back(flight.get());

    aircraftTypes_.push_back(
        std::move(aircraftType)
    );

    aircrafts_.push_back(
        std::move(aircraft)
    );

    ownedFlights_.push_back(
        std::move(flight)
    );
}

const std::vector<const Flight*>&
FlightScenario::getFlights() const
{
    return flights_;
}

Flight* FlightScenario::findFlight(
    const std::string& flightNumber
)
{
    for (const Flight* flight : flights_)
    {
        if (flight->getFlightNumber() == flightNumber)
        {
            return const_cast<Flight*>(flight);
        }
    }

    return nullptr;
}


const Flight*
FlightScenario::findFlight(
    const std::string& flightNumber
) const
{
    for (const Flight* flight : flights_)
    {
        if (flight->getFlightNumber() == flightNumber)
        {
            return flight;
        }
    }

    return nullptr;
}
