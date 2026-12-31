#pragma once

#include "models/Stand.hpp"

class StandGeometry
{
public:
    static double distanceMeters(
        const Stand& first,
        const Stand& second
    );
};
