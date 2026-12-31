#pragma once

#include <optional>
#include <string>

#include "models/GeoCoordinate.hpp"

enum class TaxiwayNodeType
{
    RunwayAccess,
    TaxiwayIntersection,
    ApronAccess,
    StandAccess
};

struct TaxiwayNode
{
    std::string id;
    TaxiwayNodeType type;

    std::optional<GeoCoordinate> coordinate;
};
