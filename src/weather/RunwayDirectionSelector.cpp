#include "weather/RunwayDirectionSelector.hpp"

#include <cmath>

double RunwayDirectionSelector::angularDifference(
    double first,
    double second
)
{
    double difference =
        std::fmod(
            std::fabs(first - second),
            360.0
        );

    if (difference > 180.0)
    {
        difference = 360.0 - difference;
    }

    return difference;
}

SelectedRunway RunwayDirectionSelector::select(
    const Wind& wind
) const
{
    const double difference01 =
        angularDifference(
            wind.getDirectionDegrees(),
            10.0
        );

    const double difference19 =
        angularDifference(
            wind.getDirectionDegrees(),
            190.0
        );

    if (difference01 <= difference19)
    {
        return {
            "01",
            10.0
        };
    }

    return {
        "19",
        190.0
    };
}
