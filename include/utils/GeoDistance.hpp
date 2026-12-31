#pragma once

#include "models/GeoCoordinate.hpp"

class GeoDistance
{
public:
    static double haversineMeters(
        const GeoCoordinate& first,
        const GeoCoordinate& second
    );
};
