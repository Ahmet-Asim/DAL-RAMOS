#pragma once

#include <string>
#include <vector>

#include "weather/RunwayAccessPoint.hpp"

class RunwayAccessDataLoader
{
public:
    static std::vector<RunwayAccessPoint> load(
        const std::string& filename
    );
};
