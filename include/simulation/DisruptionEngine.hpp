#pragma once

#include <string>
#include <unordered_set>

class Flight;

class DisruptionEngine
{
public:
    bool closeStand(
        const std::string& standId
    );

    bool openStand(
        const std::string& standId
    );

    bool delayFlight(
        Flight& flight,
        int minutes
    );

    bool isStandClosed(
        const std::string& standId
    ) const;

    const std::unordered_set<std::string>&
    getClosedStands() const;

private:
    std::unordered_set<std::string> closedStands_;
};
