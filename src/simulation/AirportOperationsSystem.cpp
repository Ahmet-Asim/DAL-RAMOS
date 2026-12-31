#include "simulation/AirportOperationsSystem.hpp"

#include "models/Flight.hpp"

#include <stdexcept>
#include <algorithm>
#include <utility>

AirportOperationsSystem::AirportOperationsSystem(
    Wind wind,
    const std::string& storageFilename
)
    : wind_(wind),
      selectedRunway_(
          RunwayDirectionSelector{}.select(wind_)
      ),
      runwayAccessPoints_(
          RunwayAccessDataLoader::load(
              "data/airport/runway/access.csv"
          )
      ),
      catalogue_(DalamanStandData::create()),
      taxiwayGraph_(DalamanTaxiwayData::create()),
      routeEngine_(taxiwayGraph_),
      geometryCatalogue_(TaxiwayGeometryCatalogue::load(
          "data/airport/taxi/geometry_distances.csv")),
      standRoutingEngine_(routeEngine_, &geometryCatalogue_),
      simulationClock_(TimePoint(0, 0)),
      storage_(storageFilename)
{
    storage_.initialize();
    const int savedMinutes = storage_.getSimulationTime(-1);
    if (savedMinutes >= 0)
    {
        simulationClock_.reset(TimePoint(savedMinutes / 60, savedMinutes % 60));
        simulationTimeLoaded_ = true;
    }
    for (const std::string& standId :
         storage_.getClosedStands())
    {
        disruptionEngine_.closeStand(
            standId
        );
    }

    for (const auto& [from, to] :
         storage_.getBlockedTaxiways())
    {
        taxiwayGraph_.blockBidirectionalEdge(
            from,
            to
        );
    }
}

void AirportOperationsSystem::addFlight(
    const Flight& flight
)
{
    const bool firstFlight =
        scenario_.getFlights().empty();

    scenario_.addFlight(flight);

    const auto savedDelay =
        storage_.getFlightDelay(
            flight.getFlightNumber()
        );

    if (savedDelay.has_value() &&
        *savedDelay > 0)
    {
        Flight* storedFlight =
            scenario_.findFlight(
                flight.getFlightNumber()
            );

        if (storedFlight != nullptr)
        {
            storedFlight->applyDelay(
                *savedDelay
            );
        }
    }

    if (firstFlight && !simulationTimeLoaded_)
    {
        simulationClock_.reset(flight.getArrival());
    }
}

bool AirportOperationsSystem::reserveStand(
    const std::string& standId,
    const std::string& flightNumber,
    const TimePoint& start,
    const TimePoint& end
)
{
    return occupancy_.reserve(
        standId,
        flightNumber,
        start,
        end
    );
}

GlobalOptimizationResult
AirportOperationsSystem::runGlobalOptimization()
{
    RunwayAccessResolver resolver(
        runwayAccessPoints_
    );

    const auto* arrivalAccess =
        resolver.resolve(
            selectedRunway_,
            "ARRIVAL"
        );

    const auto* departureAccess =
        resolver.resolve(
            selectedRunway_,
            "DEPARTURE"
        );

    if (arrivalAccess == nullptr ||
        departureAccess == nullptr)
    {
        throw std::runtime_error(
            "Incomplete runway access mapping for RWY " +
            selectedRunway_.designator
        );
    }

    auto result =
        optimizer_.optimize(
            scenario_.getFlights(),
            catalogue_,
            compatibilityEngine_,
            occupancy_,
            standRoutingEngine_,
            arrivalAccess->taxiNode,
            departureAccess->taxiNode,
            disruptionEngine_.getClosedStands()
        );

    storage_.setSimulationTime(simulationClock_.now().toMinutes());
    storage_.saveOptimization(
        scenario_,
        result,
        selectedRunway_.designator
    );

    return result;
}

const StandCatalogue&
AirportOperationsSystem::getStandCatalogue() const
{
    return catalogue_;
}

StandOccupancy&
AirportOperationsSystem::getOccupancy()
{
    return occupancy_;
}

const StandOccupancy& AirportOperationsSystem::getOccupancy() const
{
    return occupancy_;
}

bool AirportOperationsSystem::hasStand(const std::string& standId) const
{
    const auto& stands = catalogue_.getStands();
    return std::any_of(stands.begin(), stands.end(), [&](const Stand& stand)
        { return stand.getId() == standId; });
}


const SelectedRunway&
AirportOperationsSystem::getSelectedRunway() const
{
    return selectedRunway_;
}

bool AirportOperationsSystem::closeStand(
    const std::string& standId
)
{
    if (!hasStand(standId)) return false;
    const bool changed =
        disruptionEngine_.closeStand(
            standId
        );

    if (changed)
    {
        storage_.setStandClosed(
            standId,
            true
        );

        storage_.saveEvent(
            "STAND_CLOSED",
            standId,
            "Stand " + standId + " closed"
        );
    }

    return changed;
}

bool AirportOperationsSystem::openStand(
    const std::string& standId
)
{
    if (!hasStand(standId)) return false;
    const bool changed =
        disruptionEngine_.openStand(
            standId
        );

    if (changed)
    {
        storage_.setStandClosed(
            standId,
            false
        );

        storage_.saveEvent(
            "STAND_OPENED",
            standId,
            "Stand " + standId + " opened"
        );
    }

    return changed;
}

bool AirportOperationsSystem::isStandClosed(
    const std::string& standId
) const
{
    return disruptionEngine_.isStandClosed(
        standId
    );
}

bool AirportOperationsSystem::delayFlight(
    const std::string& flightNumber,
    int minutes
)
{
    Flight* flight =
        scenario_.findFlight(
            flightNumber
        );

    if (flight == nullptr)
    {
        return false;
    }

    if (!disruptionEngine_.delayFlight(
            *flight,
            minutes))
    {
        return false;
    }

    storage_.setFlightDelay(
        flightNumber,
        flight->getDelayMinutes()
    );

    storage_.saveEvent(
        "FLIGHT_DELAYED",
        flightNumber,
        "Flight " +
            flightNumber +
            " delayed by " +
            std::to_string(
                minutes
            ) +
            " minutes"
    );

    return true;
}
const Flight* AirportOperationsSystem::findFlight(
    const std::string& flightNumber
) const
{
    return scenario_.findFlight(
        flightNumber
    );
}

bool AirportOperationsSystem::blockTaxiway(
    const std::string& from,
    const std::string& to
)
{
    const bool changed =
        taxiwayGraph_.blockBidirectionalEdge(
            from,
            to
        );

    if (changed)
    {
        storage_.setTaxiwayBlocked(
            from,
            to,
            true
        );

        storage_.saveEvent(
            "TAXIWAY_BLOCKED",
            from + "->" + to,
            "Taxiway segment " +
                from + " -> " +
                to +
                " blocked"
        );
    }

    return changed;
}

bool AirportOperationsSystem::unblockTaxiway(
    const std::string& from,
    const std::string& to
)
{
    const bool changed =
        taxiwayGraph_.unblockBidirectionalEdge(
            from,
            to
        );

    if (changed)
    {
        storage_.setTaxiwayBlocked(
            from,
            to,
            false
        );

        storage_.saveEvent(
            "TAXIWAY_OPENED",
            from + "->" + to,
            "Taxiway segment " +
                from + " -> " +
                to +
                " opened"
        );
    }

    return changed;
}

void AirportOperationsSystem::advanceSimulation(
    int minutes
)
{
    simulationClock_.advanceMinutes(
        minutes
    );

    storage_.setSimulationTime(
        simulationClock_.now().toMinutes()
    );
}

void AirportOperationsSystem::resetSimulation(
    int startMinutes
)
{
    if (startMinutes < 0 || startMinutes >= 24 * 60)
        throw std::invalid_argument("Simulation time must remain within the same day");
    for (const Flight* flight : scenario_.getFlights())
        scenario_.findFlight(flight->getFlightNumber())->clearDelay();
    for (const std::string& standId :
         storage_.getClosedStands())
    {
        disruptionEngine_.openStand(
            standId
        );
    }

    for (const auto& [from, to] :
         storage_.getBlockedTaxiways())
    {
        taxiwayGraph_.unblockBidirectionalEdge(
            from,
            to
        );
    }

    storage_.resetOperationalState(
        startMinutes
    );

    simulationClock_.reset(
        TimePoint(
            startMinutes / 60,
            startMinutes % 60
        )
    );

    simulationTimeLoaded_ = true;
}

const TimePoint&
AirportOperationsSystem::getSimulationTime() const
{
    return simulationClock_.now();
}

FlightState
AirportOperationsSystem::getFlightState(
    const std::string& flightNumber
) const
{
    const Flight* flight =
        scenario_.findFlight(
            flightNumber
        );

    if (flight == nullptr)
    {
        throw std::invalid_argument(
            "Flight not found: " +
            flightNumber
        );
    }

    return FlightStateResolver::resolve(
        *flight,
        simulationClock_.now()
    );
}
