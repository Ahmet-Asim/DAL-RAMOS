#pragma once

#include <string>
#include <vector>

#include "allocation/CompatibilityEngine.hpp"
#include "allocation/StandCatalogue.hpp"
#include "allocation/StandOccupancy.hpp"

#include "data/DalamanStandData.hpp"
#include "data/DalamanTaxiwayData.hpp"
#include "data/RunwayAccessDataLoader.hpp"
#include "data/TaxiwayGeometryCatalogue.hpp"

#include "graph/StandRoutingEngine.hpp"
#include "graph/TaxiRouteEngine.hpp"
#include "graph/TaxiwayGraph.hpp"

#include "simulation/FlightScenario.hpp"
#include "simulation/GlobalStandOptimizer.hpp"
#include "simulation/DisruptionEngine.hpp"
#include "simulation/SimulationClock.hpp"
#include "simulation/FlightStateResolver.hpp"
#include "storage/OperationStorage.hpp"

#include "weather/RunwayAccessResolver.hpp"
#include "weather/RunwayDirectionSelector.hpp"
#include "weather/Wind.hpp"
#include "weather/SelectedRunway.hpp"

class Flight;

class AirportOperationsSystem
{
public:
    explicit AirportOperationsSystem(
    Wind wind,
    const std::string& storageFilename = "dal_ramos.db"
);

    void addFlight(
        const Flight& flight
    );

    bool reserveStand(
        const std::string& standId,
        const std::string& flightNumber,
        const TimePoint& start,
        const TimePoint& end
    );

    GlobalOptimizationResult runGlobalOptimization();

    bool closeStand(
        const std::string& standId
    );

    bool openStand(
        const std::string& standId
    );

    bool delayFlight(
        const std::string& flightNumber,
        int minutes
    );

    bool blockTaxiway(
        const std::string& from,
        const std::string& to
    );

    bool unblockTaxiway(
        const std::string& from,
        const std::string& to
    );

    void advanceSimulation(
        int minutes
    );

    void resetSimulation(
    int startMinutes
    );

    const TimePoint& getSimulationTime() const;

    FlightState getFlightState(
        const std::string& flightNumber
    ) const;


    const Flight* findFlight(
        const std::string& flightNumber
    ) const;

    bool isStandClosed(
        const std::string& standId
    ) const;

    const StandCatalogue& getStandCatalogue() const;

    StandOccupancy& getOccupancy();
    const StandOccupancy& getOccupancy() const;
    bool hasStand(const std::string& standId) const;

    const SelectedRunway& getSelectedRunway() const;

private:
    Wind wind_;

    SelectedRunway selectedRunway_;

    std::vector<RunwayAccessPoint> runwayAccessPoints_;

    StandCatalogue catalogue_;
    StandOccupancy occupancy_;

    TaxiwayGraph taxiwayGraph_;
    TaxiRouteEngine routeEngine_;
    TaxiwayGeometryCatalogue geometryCatalogue_;
    StandRoutingEngine standRoutingEngine_;

    CompatibilityEngine compatibilityEngine_;

    FlightScenario scenario_;
    GlobalStandOptimizer optimizer_;
    DisruptionEngine disruptionEngine_;
    SimulationClock simulationClock_;
    bool simulationTimeLoaded_ = false;
    OperationStorage storage_;
};
