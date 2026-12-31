#pragma once

#include "models/GeoCoordinate.hpp"

#include <string>

class CoordinateParser
{
public:
    static GeoCoordinate parse(
        const std::string& latitude,
        const std::string& longitude
    );
};