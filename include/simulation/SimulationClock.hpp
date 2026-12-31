#pragma once

#include "models/TimePoint.hpp"

class SimulationClock
{
public:
    explicit SimulationClock(
        TimePoint start
    );

    const TimePoint& now() const;

    void advanceMinutes(
        int minutes
    );

    void reset(
        TimePoint start
    );

private:
    TimePoint currentTime_;
};
