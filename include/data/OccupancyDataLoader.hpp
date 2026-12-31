#pragma once

#include <string>

class StandOccupancy;

class OccupancyDataLoader
{
public:
    static void load(
        const std::string& filename,
        StandOccupancy& occupancy
    );
};
