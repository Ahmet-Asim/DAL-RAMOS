#include <cassert>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <iostream>

#include "data/AircraftTypeCatalog.hpp"
#include "data/FlightDataLoader.hpp"
#include "data/OccupancyDataLoader.hpp"
#include "data/RunwayAccessDataLoader.hpp"
#include "data/TaxiwayDataLoader.hpp"
#include "data/TaxiwayGeometryDataLoader.hpp"
#include "data/TaxiwayGeometryCatalogue.hpp"
#include "data/WindDataLoader.hpp"

#include "allocation/StandOccupancy.hpp"

namespace
{
    constexpr const char* geometryHeader =
        "group,stand_id,runway_corridor_m,connector_m,stand_branch_m,"
        "one_way_m,round_trip_m,validated,source";
    constexpr const char* validGeometryRow =
        "B1,55,1413.49,20.59,949.30,2383.38,4766.77,false,ESTIMATED_FROM_AIP_GEOMETRY";

    struct TemporaryCsv
    {
        std::filesystem::path path;
        explicit TemporaryCsv(const std::string& contents)
        {
            static unsigned sequence = 0;
            path = std::filesystem::temp_directory_path() /
                ("ramos_geometry_" + std::to_string(
                    std::chrono::steady_clock::now().time_since_epoch().count()) +
                 "_" + std::to_string(sequence++) + ".csv");
            std::ofstream file(path);
            file << contents;
            assert(file.good());
        }
        ~TemporaryCsv()
        {
            std::error_code error;
            std::filesystem::remove(path, error);
        }
    };

    void rejectsGeometry(const std::string& contents)
    {
        TemporaryCsv csv(contents);
        bool rejected = false;
        try
        {
            TaxiwayGeometryDataLoader::load(csv.path.string());
        }
        catch (const std::runtime_error&)
        {
            rejected = true;
        }
        assert(rejected);
    }

    std::string changedGeometryField(std::size_t index, const std::string& value)
    {
        std::vector<std::string> fields{
            "B1", "55", "1413.49", "20.59", "949.30", "2383.38",
            "4766.77", "false", "ESTIMATED_FROM_AIP_GEOMETRY"
        };
        fields[index] = value;
        std::string row;
        for (const auto& field : fields)
        {
            if (!row.empty()) row += ',';
            row += field;
        }
        return std::string(geometryHeader) + "\n" + row + "\n";
    }

    void testGeometryValidation()
    {
        // Preserve all supplied independently rounded geometry-v2 totals.
        const auto rows = TaxiwayGeometryDataLoader::load(
            "data/airport/taxi/geometry_distances.csv");
        for (const auto& row : rows)
        {
            assert(std::isfinite(row.oneWayMeters));
            assert(std::abs(row.oneWayMeters - row.runwayCorridorMeters -
                            row.connectorMeters - row.standBranchMeters) < 0.020001);
            assert(std::abs(row.roundTripMeters - 2 * row.oneWayMeters) < 0.020001);
            assert(!row.validated);
            assert(row.source == "ESTIMATED_FROM_AIP_GEOMETRY");
        }
        TemporaryCsv crlf(std::string(geometryHeader) + "\r\n" + validGeometryRow + "\r\n\r\n");
        const auto loaded = TaxiwayGeometryDataLoader::load(crlf.path.string());
        assert(loaded.size() == 1);
        assert(loaded.front().roundTripMeters == 4766.77);

        rejectsGeometry("");
        rejectsGeometry(std::string(geometryHeader) + "\n");
        rejectsGeometry(std::string("wrong,header\n") + validGeometryRow + "\n");
        rejectsGeometry(std::string(geometryHeader) + "\nB1,55,1413.49\n");
        rejectsGeometry(std::string(geometryHeader) + "\n" + validGeometryRow + ",extra\n");
        rejectsGeometry(std::string(geometryHeader) + "\n" + validGeometryRow + ",\n");
        rejectsGeometry(std::string(geometryHeader) + "\n" + validGeometryRow + "\n" + validGeometryRow + "\n");
        rejectsGeometry(changedGeometryField(0, "UNKNOWN"));
        rejectsGeometry(changedGeometryField(1, ""));
        for (std::size_t field = 2; field <= 6; ++field)
        {
            for (const auto* token : {"nan", "inf", "-inf", "1e999", "100m", "1.0junk", " 100", "100 ", "", "-1"})
            {
                rejectsGeometry(changedGeometryField(field, token));
            }
        }
        rejectsGeometry(changedGeometryField(2, "0"));
        rejectsGeometry(changedGeometryField(4, "0"));
        rejectsGeometry(changedGeometryField(5, "2384.00"));
        rejectsGeometry(changedGeometryField(6, "4767.00"));
        rejectsGeometry(changedGeometryField(7, "TRUE"));
        rejectsGeometry(changedGeometryField(7, "true"));
        rejectsGeometry(changedGeometryField(8, ""));

        // Exact tolerance boundary accepts rounding, not a material discrepancy.
        TemporaryCsv withinTolerance(changedGeometryField(6, "4766.78"));
        assert(TaxiwayGeometryDataLoader::load(withinTolerance.path.string()).size() == 1);
        rejectsGeometry(changedGeometryField(6, "4766.79"));
    }
}

int main()
{
    testGeometryValidation();

    // ========================================
    // TEST 1 — AIRCRAFT TYPE CSV
    // ========================================

    const auto aircraftTypes =
        AircraftTypeCatalog::load(
            "data/aircraft/aircraft_types.csv"
        );

    const auto* a320 =
        aircraftTypes.find("A320");

    assert(a320 != nullptr);
    assert(a320->getTypeCode() == "A320");


    // ========================================
    // TEST 2 — FLIGHT CSV
    // ========================================

    const auto scenario =
        FlightDataLoader::load(
            "data/flights/sample_schedule.csv",
            "data/aircraft/aircraft_types.csv"
        );

    assert(
        scenario.getFlights().size() == 4
    );

    assert(
        scenario.findFlight("TK1234") != nullptr
    );

    assert(
        scenario.findFlight("PC2222") != nullptr
    );

    // ========================================
    // TEST 3 — OCCUPANCY CSV
    // ========================================

    StandOccupancy occupancy;

    OccupancyDataLoader::load(
        "data/occupancy/initial_occupancy.csv",
        occupancy
    );

    assert(
        occupancy.getReservations("50").size() == 1
    );

    assert(
        occupancy.getReservations("52").size() == 1
    );

    assert(
        occupancy.getReservations("54").size() == 1
    );


    // ========================================
    // TEST 4 — WEATHER CSV
    // ========================================

    const auto wind =
        WindDataLoader::load(
            "data/weather/current.csv"
        );

    assert(
        wind.getDirectionDegrees() >= 0.0
    );

    assert(
        wind.getDirectionDegrees() < 360.0
    );

    assert(
        wind.getSpeedKnots() >= 0.0
    );


    // ========================================
    // TEST 5 — TAXIWAY CSV
    // ========================================

    const auto graph =
        TaxiwayDataLoader::load(
            "data/airport/taxi/edges.csv"
        );

    const auto stats =
        graph.getStatistics();

    assert(stats.nodeCount > 0);
    assert(stats.directedEdgeCount > 0);
    assert(stats.provisionalEdgeCount > 0);

    // ========================================
    // ========================================
    // TEST 6 — TAXIWAY GEOMETRY CSV
    // ========================================

    const auto geometryDistances =
        TaxiwayGeometryDataLoader::load(
            "data/airport/taxi/geometry_distances.csv"
        );

    assert(
        geometryDistances.size() == 9
    );

    const TaxiwayGeometryDistance* stand55Geometry =
        nullptr;

    for (const auto& entry : geometryDistances)
    {
        if (entry.group == "B1" &&
            entry.standId == "55")
        {
            stand55Geometry = &entry;
            break;
        }
    }

    assert(stand55Geometry != nullptr);

    assert(
        stand55Geometry->standBranchMeters > 949.0 &&
        stand55Geometry->standBranchMeters < 950.0
    );

    assert(
        stand55Geometry->oneWayMeters > 2383.0 &&
        stand55Geometry->oneWayMeters < 2384.0
    );

    assert(
        stand55Geometry->roundTripMeters > 4766.0 &&
        stand55Geometry->roundTripMeters < 4767.0
    );

    assert(
        !stand55Geometry->validated
    );

    assert(
        stand55Geometry->source ==
        "ESTIMATED_FROM_AIP_GEOMETRY"
    );


    // TEST 7 — TAXIWAY GEOMETRY CATALOGUE
    // ========================================

    const auto geometryCatalogue =
        TaxiwayGeometryCatalogue::load(
            "data/airport/taxi/geometry_distances.csv"
        );

    const auto* stand55 =
        geometryCatalogue.find("55");

    assert(stand55 != nullptr);

    assert(
        stand55->standBranchMeters > 949.0 &&
        stand55->standBranchMeters < 950.0
    );

    assert(
        stand55->oneWayMeters > 2383.0 &&
        stand55->oneWayMeters < 2384.0
    );

    assert(
        stand55->roundTripMeters > 4766.0 &&
        stand55->roundTripMeters < 4767.0
    );

    assert(
        stand55->source ==
        "ESTIMATED_FROM_AIP_GEOMETRY"
    );

    assert(!stand55->validated);

    assert(
        geometryCatalogue.find("999") == nullptr
    );


    // ========================================
    // TEST 8 — RUNWAY ACCESS CSV
    // ========================================

    const auto accessPoints =
        RunwayAccessDataLoader::load(
            "data/airport/runway/access.csv"
        );

    bool foundArrival19 = false;
    bool foundDeparture19 = false;

    for (const auto& point : accessPoints)
    {
        if (point.runway == "19" &&
            point.operation == "ARRIVAL")
        {
            foundArrival19 = true;
            assert(!point.taxiNode.empty());
        }

        if (point.runway == "19" &&
            point.operation == "DEPARTURE")
        {
            foundDeparture19 = true;
            assert(!point.taxiNode.empty());
        }
    }

    assert(foundArrival19);
    assert(foundDeparture19);

    std::cout
        << "ALL DATA LOADER TESTS PASSED\n";

    return 0;
}
