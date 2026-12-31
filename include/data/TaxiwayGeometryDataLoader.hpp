#pragma once

#include <string>
#include <vector>

struct TaxiwayGeometryDistance
{
    std::string group;
    std::string standId;

    double runwayCorridorMeters = 0.0;
    double connectorMeters = 0.0;
    double standBranchMeters = 0.0;
    double oneWayMeters = 0.0;
    double roundTripMeters = 0.0;

    bool validated = false;
    std::string source;
};

class TaxiwayGeometryDataLoader
{
public:
    static std::vector<TaxiwayGeometryDistance> load(
        const std::string& filename
    );
};
