#pragma once

#include <string>

#include "weather/Wind.hpp"
#include "weather/SelectedRunway.hpp"

class RunwayDirectionSelector
{
public:
    SelectedRunway select(
        const Wind& wind
    ) const;

private:
    static double angularDifference(
        double first,
        double second
    );
};
