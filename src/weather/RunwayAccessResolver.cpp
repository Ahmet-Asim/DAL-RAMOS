#include "weather/RunwayAccessResolver.hpp"
#include <utility>

RunwayAccessResolver::RunwayAccessResolver(
    std::vector<RunwayAccessPoint> points
)
    : points_(std::move(points))
{
}

const RunwayAccessPoint*
RunwayAccessResolver::resolve(
    const SelectedRunway& runway,
    const std::string& operation
) const
{
    for (const auto& point : points_)
    {
        if (point.runway == runway.designator &&
            point.operation == operation)
        {
            return &point;
        }
    }

    return nullptr;
}
