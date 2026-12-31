#pragma once

#include "weather/RunwayAccessPoint.hpp"
#include "weather/SelectedRunway.hpp"

#include <string>
#include <vector>

class RunwayAccessResolver
{
public:
    explicit RunwayAccessResolver(
        std::vector<RunwayAccessPoint> points
    );

    const RunwayAccessPoint* resolve(
        const SelectedRunway& runway,
        const std::string& operation
    ) const;

private:
    std::vector<RunwayAccessPoint> points_;
};
