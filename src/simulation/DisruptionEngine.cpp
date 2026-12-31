#include "simulation/DisruptionEngine.hpp"

bool DisruptionEngine::closeStand(
    const std::string& standId
)
{
    return closedStands_.insert(
        standId
    ).second;
}

bool DisruptionEngine::openStand(
    const std::string& standId
)
{
    return closedStands_.erase(
        standId
    ) > 0;
}

bool DisruptionEngine::isStandClosed(
    const std::string& standId
) const
{
    return closedStands_.contains(
        standId
    );
}

const std::unordered_set<std::string>&
DisruptionEngine::getClosedStands() const
{
    return closedStands_;
}

#include "models/Flight.hpp"

bool DisruptionEngine::delayFlight(
    Flight& flight,
    int minutes
)
{
    if (minutes <= 0)
    {
        return false;
    }

    flight.applyDelay(minutes);

    return true;
}
