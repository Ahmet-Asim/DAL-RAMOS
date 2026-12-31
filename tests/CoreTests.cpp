#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

#include "data/DalamanStandData.hpp"
#include "data/TaxiwayGeometryCatalogue.hpp"
#include "data/FlightDataLoader.hpp"
#include "data/OccupancyDataLoader.hpp"
#include "data/DalamanTaxiwayData.hpp"
#include "utils/GeoDistance.hpp"
#include "utils/StandGeometry.hpp"

#include "allocation/CompatibilityEngine.hpp"
#include "allocation/StandCatalogue.hpp"
#include "allocation/StandOccupancy.hpp"

#include "models/Aircraft.hpp"
#include "models/AircraftType.hpp"
#include "models/Flight.hpp"
#include "models/TimePoint.hpp"

#include "graph/StandRoutingEngine.hpp"
#include "graph/TaxiRouteEngine.hpp"

#include "simulation/GlobalStandOptimizer.hpp"
#include "simulation/DisruptionEngine.hpp"

#include "weather/RunwayDirectionSelector.hpp"
#include "weather/Wind.hpp"

namespace
{
    const Stand* findStandIn(const StandCatalogue& catalogue, const std::string& id)
    {
        for (const auto& stand : catalogue.getStands())
        {
            if (stand.getId() == id) return &stand;
        }
        return nullptr;
    }

    void checkChosenPaths(const GlobalOptimizationResult& result,
                          const TaxiwayGraph& graph,
                          const std::string& arrival,
                          const std::string& departure)
    {
        for (const auto& entry : result.schedule)
        {
            const std::string standNode = "STAND_" + entry.standId;
            assert(entry.arrivalRoute.found && entry.departureRoute.found);
            assert(entry.arrivalRoute.nodes == graph.shortestPath(arrival, standNode).path);
            assert(entry.departureRoute.nodes == graph.shortestPath(standNode, departure).path);
            assert(entry.arrivalRoute.nodes.front() == arrival);
            assert(entry.departureRoute.nodes.back() == departure);
            assert(entry.cost == entry.arrivalRoute.cost + entry.departureRoute.cost);
            assert(!entry.routeValidated);
        }
    }

    void testGeometryRoutingAndOptimization()
    {
        const auto geometry = TaxiwayGeometryCatalogue::load(
            "data/airport/taxi/geometry_distances.csv");
        const auto catalogue = DalamanStandData::create();
        auto graph = DalamanTaxiwayData::create();
        const TaxiRouteEngine routeEngine(graph);
        const StandRoutingEngine routing(routeEngine, &geometry);
        const StandRoutingEngine noGeometry(routeEngine);
        const auto* stand55 = findStandIn(catalogue, "55");
        const auto* stand49 = findStandIn(catalogue, "49");
        assert(stand55 && stand49);

        const auto candidates = routing.evaluateRoundTrip({stand55}, "RWY_F", "RWY_F");
        assert(candidates.size() == 1);
        const auto& candidate = candidates.front();
        assert((candidate.arrivalRoute.nodes == std::vector<std::string>{
            "RWY_F", "F_B1", "APRON_B1", "STAND_55"}));
        assert((candidate.departureRoute.nodes == std::vector<std::string>{
            "STAND_55", "APRON_B1", "F_B1", "RWY_F"}));
        assert(candidate.totalCost == 54.0);
        assert(candidate.arrivalRoute.distanceMeters == 0.0);
        assert(candidate.arrivalRoute.estimatedPhysicalDistanceMeters == 2383.38);
        assert(candidate.departureRoute.estimatedPhysicalDistanceMeters == 2383.38);
        assert(candidate.estimatedRoundTripMeters == 4766.77);
        assert(candidate.geometrySource == "ESTIMATED_FROM_AIP_GEOMETRY");
        assert(!candidate.arrivalRoute.geometryValidated);
        assert(!candidate.departureRoute.geometryValidated);
        assert(!candidate.arrivalRoute.validated);
        assert(!candidate.departureRoute.validated);

        const auto a1 = routing.evaluateRoundTrip({stand49}, "RWY_F", "RWY_F");
        assert(a1.size() == 1);
        assert((a1.front().arrivalRoute.nodes == std::vector<std::string>{
            "RWY_F", "F_B1", "F_A1", "APRON_A1", "STAND_49"}));
        assert(a1.front().estimatedRoundTripMeters == 4665.02);
        const auto oneWay = routing.evaluate({stand55}, "RWY_F");
        assert(oneWay.front().route.estimatedPhysicalDistanceMeters == 2383.38);
        assert(!oneWay.front().estimatedRoundTripMeters);
        const auto absent = noGeometry.evaluateRoundTrip({stand55}, "RWY_F", "RWY_F");
        assert(!absent.front().arrivalRoute.estimatedPhysicalDistanceMeters);
        assert(!absent.front().estimatedRoundTripMeters);
        assert(absent.front().geometrySource.empty());

        const auto otherStart = routing.evaluateRoundTrip({stand55}, "RWY_B", "RWY_B");
        assert(otherStart.size() == 1);
        assert(otherStart.front().totalCost == 54.0);
        assert(otherStart.front().arrivalRoute.nodes.front() == "RWY_B");
        assert(!otherStart.front().arrivalRoute.estimatedPhysicalDistanceMeters);
        assert(!otherStart.front().departureRoute.estimatedPhysicalDistanceMeters);
        assert(!otherStart.front().estimatedRoundTripMeters);
        assert(otherStart.front().arrivalRoute.geometrySource.empty());
        assert(otherStart.front().departureRoute.geometrySource.empty());

        const auto mixed = routing.evaluateRoundTrip({stand55}, "RWY_F", "RWY_B");
        assert(mixed.front().arrivalRoute.estimatedPhysicalDistanceMeters == 2383.38);
        assert(!mixed.front().departureRoute.estimatedPhysicalDistanceMeters);
        assert(!mixed.front().estimatedRoundTripMeters);
        assert(mixed.front().arrivalRoute.geometrySource == "ESTIMATED_FROM_AIP_GEOMETRY");
        assert(mixed.front().departureRoute.geometrySource.empty());
        assert(routing.evaluateRoundTrip({stand55}, "MISSING", "RWY_F").empty());

        const auto scenario = FlightDataLoader::load(
            "data/flights/sample_schedule.csv", "data/aircraft/aircraft_types.csv");
        StandOccupancy occupancy;
        OccupancyDataLoader::load("data/occupancy/initial_occupancy.csv", occupancy);
        CompatibilityEngine compatibility;
        GlobalStandOptimizer optimizer;
        const auto normal = optimizer.optimize(scenario.getFlights(), catalogue,
            compatibility, occupancy, routing, "RWY_F", "RWY_F");
        assert(normal.found && normal.schedule.size() == 4);
        assert(normal.totalCost == 216.0);
        assert(normal.estimatedTotalDistanceMeters.has_value());
        assert(normal.geometryTieBreakUsed);
        assert(std::abs(*normal.estimatedTotalDistanceMeters - 16243.76) < 0.001);
        checkChosenPaths(normal, graph, "RWY_F", "RWY_F");
        for (const auto& entry : normal.schedule)
        {
            // A1/49 is physically shorter than B1/56, but costs more operationally.
            assert(entry.standId == "56" || entry.standId == "57");
            assert(entry.estimatedRoundTripMeters == geometry.find(entry.standId)->roundTripMeters);
            assert(entry.geometrySource == "ESTIMATED_FROM_AIP_GEOMETRY");
        }
        auto reversedFlights = scenario.getFlights();
        std::reverse(reversedFlights.begin(), reversedFlights.end());
        const auto repeated = optimizer.optimize(reversedFlights, catalogue,
            compatibility, occupancy, routing, "RWY_F", "RWY_F");
        assert(repeated.estimatedTotalDistanceMeters == normal.estimatedTotalDistanceMeters);
        for (std::size_t i = 0; i < normal.schedule.size(); ++i)
        {
            assert(normal.schedule[i].flightNumber == repeated.schedule[i].flightNumber);
            assert(normal.schedule[i].standId == repeated.schedule[i].standId);
        }

        assert(graph.blockBidirectionalEdge("F_B1", "APRON_B1"));
        assert(routing.evaluateRoundTrip({stand55}, "RWY_F", "RWY_F").empty());
        const auto blocked = optimizer.optimize(scenario.getFlights(), catalogue,
            compatibility, occupancy, routing, "RWY_F", "RWY_F");
        assert(blocked.found && blocked.totalCost == 224.0);
        assert(blocked.estimatedTotalDistanceMeters.has_value());
        assert(std::abs(*blocked.estimatedTotalDistanceMeters - 22381.54) < 0.001);
        checkChosenPaths(blocked, graph, "RWY_F", "RWY_F");
        for (const auto& entry : blocked.schedule)
        {
            assert(entry.standId == "49" || entry.standId == "51");
        }
        assert(graph.unblockBidirectionalEdge("F_B1", "APRON_B1"));
        const auto restored = optimizer.optimize(scenario.getFlights(), catalogue,
            compatibility, occupancy, routing, "RWY_F", "RWY_F");
        assert(restored.found && restored.totalCost == 216.0);
        assert(restored.estimatedTotalDistanceMeters == normal.estimatedTotalDistanceMeters);
        checkChosenPaths(restored, graph, "RWY_F", "RWY_F");

        const auto uncovered = optimizer.optimize(scenario.getFlights(), catalogue,
            compatibility, occupancy, routing, "RWY_B", "RWY_B");
        assert(uncovered.found && uncovered.totalCost == 216.0);
        assert(!uncovered.estimatedTotalDistanceMeters);
        assert(!uncovered.geometryTieBreakUsed);
        checkChosenPaths(uncovered, graph, "RWY_B", "RWY_B");
        for (const auto& entry : uncovered.schedule)
        {
            assert(!entry.estimatedRoundTripMeters);
            assert(!entry.arrivalRoute.estimatedPhysicalDistanceMeters);
            assert(!entry.departureRoute.estimatedPhysicalDistanceMeters);
        }

        // A long stay must yield the nearest stand to two successive short stays:
        // this needs a global secondary objective, not a greedy per-flight order.
        AircraftType type("A320", "Airbus A320", 37.57, 35.80);
        Aircraft aircraft("TEST-GEOMETRY", type);
        Flight longStay("LONG", "TEST", aircraft, TimePoint(8, 0), TimePoint(12, 0));
        Flight shortStay1("SHORT1", "TEST", aircraft, TimePoint(9, 0), TimePoint(10, 0));
        Flight shortStay2("SHORT2", "TEST", aircraft, TimePoint(10, 0), TimePoint(11, 0));
        const auto globalTie = optimizer.optimize({&longStay, &shortStay1, &shortStay2},
            catalogue, compatibility, occupancy, routing, "RWY_F", "RWY_F");
        assert(globalTie.found && globalTie.totalCost == 162.0);
        assert(globalTie.schedule[0].standId == "56");
        assert(globalTie.schedule[1].standId == "57");
        assert(globalTie.schedule[2].standId == "57");
        assert(std::abs(*globalTie.estimatedTotalDistanceMeters - 11535.29) < 0.001);

        // Synthetic graph perturbations test unsupported paths; they are never
        // airport data. An RWY_F detour must not inherit the stand-only estimate.
        auto detourGraph = DalamanTaxiwayData::create();
        assert(detourGraph.blockBidirectionalEdge("RWY_F", "F_B1"));
        detourGraph.addBidirectionalEdge("RWY_F", "RWY_B", 0.5);
        const TaxiRouteEngine detourEngine(detourGraph);
        const StandRoutingEngine detourRouting(detourEngine, &geometry);
        const auto detour = detourRouting.evaluateRoundTrip({stand55}, "RWY_F", "RWY_F");
        assert(detour.size() == 1);
        assert(detour.front().arrivalRoute.nodes.front() == "RWY_F");
        assert(detour.front().arrivalRoute.nodes[1] == "RWY_B");
        assert(!detour.front().arrivalRoute.estimatedPhysicalDistanceMeters);
        assert(!detour.front().estimatedRoundTripMeters);

        // A missing estimate must not win by being treated as a zero distance.
        auto partialGraph = DalamanTaxiwayData::create();
        assert(partialGraph.blockBidirectionalEdge("APRON_B1", "STAND_57"));
        partialGraph.addBidirectionalEdge("F_B1", "STAND_57", 26.0);
        const TaxiRouteEngine partialEngine(partialGraph);
        const StandRoutingEngine partialRouting(partialEngine, &geometry);
        StandCatalogue twoStands;
        twoStands.addStand(*findStandIn(catalogue, "57"));
        twoStands.addStand(*stand55);
        const auto partial = optimizer.optimize({&longStay}, twoStands,
            compatibility, occupancy, partialRouting, "RWY_F", "RWY_F");
        assert(partial.found && partial.totalCost == 54.0);
        assert(partial.schedule.front().standId == "55");
        assert(partial.estimatedTotalDistanceMeters == 4766.77);
        assert(!partial.geometryTieBreakUsed);
    }
}

int main()
{
    testGeometryRoutingAndOptimization();

    // ========================================
    // TEST 1 — RUNWAY SELECTION
    // ========================================

    RunwayDirectionSelector selector;

    const auto runway01 =
        selector.select(
            Wind(0.0, 8.0)
        );

    const auto runway19 =
        selector.select(
            Wind(180.0, 12.0)
        );

    assert(runway01.designator == "01");
    assert(runway19.designator == "19");


    // ========================================
    // TEST 2 — STAND DATA
    // ========================================

    const auto catalogue =
        DalamanStandData::create();

    assert(
        catalogue.getStands().size() == 86
    );


    // ========================================
    // TEST 3 — TAXI ROUTE
    // ========================================

    auto graph =
        DalamanTaxiwayData::create();

    const auto route =
        graph.shortestPath(
            "RWY_F",
            "STAND_55"
        );

    assert(route.found);
    assert(route.totalCost > 0.0);

    assert(
        !route.evidenceSources.empty()
    );

    assert(
        std::find(
            route.evidenceSources.begin(),
            route.evidenceSources.end(),
            "AIP_TRAFFIC_RULE"
        ) != route.evidenceSources.end()
    );

    assert(
        std::find(
            route.evidenceSources.begin(),
            route.evidenceSources.end(),
            "MODEL_ASSUMPTION"
        ) != route.evidenceSources.end()
    );

    assert(
        std::find(
            route.path.begin(),
            route.path.end(),
            "STAND_56"
        ) == route.path.end()
    );

    assert(
        std::find(
            route.path.begin(),
            route.path.end(),
            "STAND_57"
        ) == route.path.end()
    );

    // ========================================
    // TEST 5 — AIP STAND GEOMETRY
    // ========================================

    const auto& stands =
        catalogue.getStands();

    auto findStand =
        [&](const std::string& id)
        {
            for (const auto& stand : stands)
            {
                if (stand.getId() == id)
                {
                    return &stand;
                }
            }

            return static_cast<const Stand*>(nullptr);
        };

    const Stand* stand49 =
        findStand("49");

    const Stand* stand50 =
        findStand("50");

    const Stand* stand57 =
        findStand("57");

    assert(stand49 != nullptr);
    assert(stand50 != nullptr);
    assert(stand57 != nullptr);

    const double standDistance =
        GeoDistance::haversineMeters(
            stand49->getCoordinate(),
            stand57->getCoordinate()
        );

    assert(
        standDistance > 315.0 &&
        standDistance < 325.0
    );


    // ========================================
    // TEST 4 — GLOBAL OPTIMIZER
    // ========================================

    AircraftType testA320(
        "A320",
        "Airbus A320",
        37.57,
        35.80
    );

    Aircraft testAircraft1("TEST-001", testA320);
    Aircraft testAircraft2("TEST-002", testA320);

    Flight testFlight1(
        "TEST1",
        "TEST",
        testAircraft1,
        TimePoint(18, 0),
        TimePoint(19, 0)
    );

    Flight testFlight2(
        "TEST2",
        "TEST",
        testAircraft2,
        TimePoint(18, 30),
        TimePoint(19, 30)
    );

    const auto testCatalogue =
        DalamanStandData::create();

    const auto testGraph =
        DalamanTaxiwayData::create();

    const TaxiRouteEngine testRouteEngine(testGraph);
    const StandRoutingEngine testRoutingEngine(testRouteEngine);

    CompatibilityEngine testCompatibility;
    StandOccupancy testOccupancy;
    GlobalStandOptimizer optimizer;

    const std::vector<const Flight*> testFlights{
        &testFlight1,
        &testFlight2
    };

    const auto optimization =
        optimizer.optimize(
            testFlights,
            testCatalogue,
            testCompatibility,
            testOccupancy,
            testRoutingEngine,
            "RWY_F",
            "RWY_F"
        );

    assert(optimization.found);
    assert(optimization.totalCost > 0.0);
    assert(optimization.schedule.size() == 2);

    assert(
        optimization.schedule[0].standId !=
        optimization.schedule[1].standId
    );

    // ========================================
    // TEST 6 — STAND GEOMETRY
    // ========================================

    const double d4950 =
        StandGeometry::distanceMeters(
            *stand49,
            *stand50
        );

    const double d4957 =
        StandGeometry::distanceMeters(
            *stand49,
            *stand57
        );

    assert(d4950 > 40.0);
    assert(d4950 < 41.5);

    assert(d4957 > 319.0);
    assert(d4957 < 320.5);

    // ========================================
    // TEST 7 — STAND DISRUPTION
    // ========================================

    DisruptionEngine disruption;

    assert(
        disruption.closeStand("55")
    );

    assert(
        disruption.isStandClosed("55")
    );

    assert(
        !disruption.closeStand("55")
    );

    assert(
        disruption.openStand("55")
    );

    assert(
        !disruption.isStandClosed("55")
    );

    disruption.closeStand("55");

    const std::unordered_set<std::string> closedStands{
        "55"
    };

    const auto recovery =
        optimizer.optimize(
            testFlights,
            testCatalogue,
            testCompatibility,
            testOccupancy,
            testRoutingEngine,
            "RWY_F",
            "RWY_F",
            closedStands
        );

    assert(recovery.found);
    assert(recovery.schedule.size() == 2);

    for (const auto& entry :
         recovery.schedule)
    {
        assert(entry.standId != "55");
    }

    // ========================================
    // TEST 8 — FLIGHT DELAY
    // ========================================

    const int originalArrival =
        testFlight1.getArrival().toMinutes();

    const int originalDeparture =
        testFlight1.getDeparture().toMinutes();

    testFlight1.applyDelay(30);

    assert(
        testFlight1.getDelayMinutes() == 30
    );

    assert(
        testFlight1.getArrival().toMinutes() ==
        originalArrival + 30
    );

    assert(
        testFlight1.getDeparture().toMinutes() ==
        originalDeparture + 30
    );

    testFlight1.clearDelay();

    assert(
        testFlight1.getDelayMinutes() == 0
    );

    assert(
        testFlight1.getArrival().toMinutes() ==
        originalArrival
    );

    assert(
        testFlight1.getDeparture().toMinutes() ==
        originalDeparture
    );

    // ========================================
    // TEST 9 — TAXIWAY BLOCK / UNBLOCK
    // ========================================

    const auto routeBeforeBlock =
        graph.shortestPath(
            "RWY_F",
            "STAND_55"
        );

    assert(routeBeforeBlock.found);

    assert(
        graph.blockBidirectionalEdge(
            "F_B1",
            "APRON_B1"
        )
    );

    const auto routeAfterBlock =
        graph.shortestPath(
            "RWY_F",
            "STAND_55"
        );

    assert(
        !routeAfterBlock.found
    );

    assert(
        graph.unblockBidirectionalEdge(
            "F_B1",
            "APRON_B1"
        )
    );

    const auto routeAfterUnblock =
        graph.shortestPath(
            "RWY_F",
            "STAND_55"
        );

    assert(
        routeAfterUnblock.found
    );

    std::cout
        << "ALL CORE TESTS PASSED\n";

    return 0;
}
