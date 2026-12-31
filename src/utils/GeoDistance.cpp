#include "utils/GeoDistance.hpp"

#include <cmath>

namespace
{
    constexpr double EARTH_RADIUS_METERS = 6371000.0;

    double degreesToRadians(double degrees)
    {
        constexpr double PI = 3.14159265358979323846;
        return degrees * PI / 180.0;
    }
}

double GeoDistance::haversineMeters(
    const GeoCoordinate& first,
    const GeoCoordinate& second
)
{
    const double lat1 =
        degreesToRadians(first.latitude);

    const double lat2 =
        degreesToRadians(second.latitude);

    const double deltaLat =
        degreesToRadians(
            second.latitude - first.latitude
        );

    const double deltaLon =
        degreesToRadians(
            second.longitude - first.longitude
        );

    const double a =
        std::sin(deltaLat / 2.0) *
        std::sin(deltaLat / 2.0)
        +
        std::cos(lat1) *
        std::cos(lat2) *
        std::sin(deltaLon / 2.0) *
        std::sin(deltaLon / 2.0);

    const double c =
        2.0 * std::atan2(
            std::sqrt(a),
            std::sqrt(1.0 - a)
        );

    return EARTH_RADIUS_METERS * c;
}
