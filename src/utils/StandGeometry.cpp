#include "utils/StandGeometry.hpp"

#include "utils/GeoDistance.hpp"

double StandGeometry::distanceMeters(
    const Stand& first,
    const Stand& second
)
{
    return GeoDistance::haversineMeters(
        first.getCoordinate(),
        second.getCoordinate()
    );
}
