#include "simulation/SimulationClock.hpp"

#include <stdexcept>

namespace
{
    TimePoint shiftTime(
        const TimePoint& time,
        int minutes
    )
    {
        const long long total =
            static_cast<long long>(time.toMinutes()) + minutes;

        if (total < 0 || total >= 24 * 60)
        {
            throw std::invalid_argument(
                "Simulation time must remain within the same day"
            );
        }

        return TimePoint(
            total / 60,
            total % 60
        );
    }
}

SimulationClock::SimulationClock(
    TimePoint start
)
    : currentTime_(start)
{
}

const TimePoint& SimulationClock::now() const
{
    return currentTime_;
}

void SimulationClock::advanceMinutes(
    int minutes
)
{
    if (minutes < 0)
    {
        throw std::invalid_argument(
            "Simulation clock cannot move backwards"
        );
    }

    currentTime_ =
        shiftTime(
            currentTime_,
            minutes
        );
}

void SimulationClock::reset(
    TimePoint start
)
{
    currentTime_ = start;
}
