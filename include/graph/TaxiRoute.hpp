#pragma once

#include <optional>
#include <string>
#include <vector>

struct TaxiRoute
{
    bool found = false;
    bool validated = false;
    double cost = 0.0;
    double distanceMeters = 0.0;

    std::vector<std::string> nodes;
    std::vector<std::string> evidenceSources;

    // Geometry estimates are independent of graph edge cost/distance/evidence.
    // No value means this exact path has no applicable geometry coverage.
    std::optional<double> estimatedPhysicalDistanceMeters;
    std::string geometrySource;
    bool geometryValidated = false;
};
