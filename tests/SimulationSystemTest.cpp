#include <cassert>
#include <iostream>
#include <limits>
#include <stdexcept>

#include "models/Aircraft.hpp"
#include "models/AircraftType.hpp"
#include "models/Flight.hpp"
#include "simulation/AirportOperationsSystem.hpp"

int main()
{
    AircraftType type(
        "A320",
        "Airbus A320",
        37.57,
        35.80
    );

    Aircraft aircraft(
        "SIM-001",
        type
    );

    Flight flight(
        "SIM100",
        "TEST",
        aircraft,
        TimePoint(14, 20),
        TimePoint(16, 0)
    );

    flight.applyDelay(30);
    for (const int invalidDelay : {450, std::numeric_limits<int>::max(), -1})
    {
        bool rejected = false;
        try
        {
            flight.applyDelay(invalidDelay);
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        assert(rejected);
        assert(flight.getDelayMinutes() == 30);
        assert(flight.getArrival().toMinutes() == 14 * 60 + 50);
        assert(flight.getDeparture().toMinutes() == 16 * 60 + 30);
    }
    flight.clearDelay();

    AirportOperationsSystem system(
    Wind(0.0, 8.0),
    ":memory:"
    );
    system.addFlight(flight);

    assert(
        system.getSimulationTime().toMinutes()
        ==
        14 * 60 + 20
    );

    assert(
        system.getFlightState("SIM100")
        ==
        FlightState::ARRIVING
    );

    system.advanceSimulation(4);

    assert(
        system.getFlightState("SIM100")
        ==
        FlightState::TAXIING_TO_STAND
    );

    system.advanceSimulation(1);

    assert(
        system.getFlightState("SIM100")
        ==
        FlightState::PARKED
    );

    system.advanceSimulation(89);

    assert(
        system.getFlightState("SIM100")
        ==
        FlightState::PARKED
    );

    system.advanceSimulation(1);

    assert(
        system.getFlightState("SIM100")
        ==
        FlightState::READY_FOR_DEPARTURE
    );

    system.advanceSimulation(5);

    assert(
        system.getFlightState("SIM100")
        ==
        FlightState::TAXIING_TO_RUNWAY
    );

    system.advanceSimulation(5);

    assert(
        system.getFlightState("SIM100")
        ==
        FlightState::DEPARTED
    );

    const int beforeRejectedAdvance = system.getSimulationTime().toMinutes();
    for (const int invalidAdvance : {24 * 60, std::numeric_limits<int>::max(), -1})
    {
        bool rejected = false;
        try
        {
            system.advanceSimulation(invalidAdvance);
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        assert(rejected);
        assert(system.getSimulationTime().toMinutes() == beforeRejectedAdvance);
        assert(system.getFlightState("SIM100") == FlightState::DEPARTED);
    }

    std::cout
        << "SIMULATION SYSTEM TEST PASSED\n";

    return 0;
}
