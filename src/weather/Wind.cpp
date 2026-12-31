#include "weather/Wind.hpp"

Wind::Wind(
    double directionDegrees,
    double speedKnots
)
    : directionDegrees_(directionDegrees),
      speedKnots_(speedKnots)
{
}

double Wind::getDirectionDegrees() const
{
    return directionDegrees_;
}

double Wind::getSpeedKnots() const
{
    return speedKnots_;
}
