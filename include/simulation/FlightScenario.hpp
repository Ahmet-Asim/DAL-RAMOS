#pragma once

#include <memory>
#include <string>
#include <vector>

#include "models/AircraftType.hpp"
#include "models/Aircraft.hpp"
#include "models/Flight.hpp"

class FlightScenario
{
public:
    void addFlight(const Flight& flight);

    void addOwnedFlight(
        std::unique_ptr<AircraftType> aircraftType,
        std::unique_ptr<Aircraft> aircraft,
        std::unique_ptr<Flight> flight
    );

    const std::vector<const Flight*>& getFlights() const;

    Flight* findFlight(
        const std::string& flightNumber
    );

    const Flight* findFlight(
        const std::string& flightNumber
    ) const;

private:
    std::vector<const Flight*> flights_;

    std::vector<std::unique_ptr<AircraftType>> aircraftTypes_;
    std::vector<std::unique_ptr<Aircraft>> aircrafts_;
    std::vector<std::unique_ptr<Flight>> ownedFlights_;
};
