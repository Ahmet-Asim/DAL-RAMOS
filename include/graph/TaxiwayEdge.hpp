#pragma once

#include <string>

struct TaxiwayEdge
{
    std::string to;

    // Operational routing cost.
    double cost = 0.0;

    // Physical distance when available.
    double distanceMeters = 0.0;

    bool validated = false;

    // Operationally blocked edge.
    bool blocked = false;

    std::string source;
};
