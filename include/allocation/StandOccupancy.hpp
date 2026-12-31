#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "allocation/StandReservation.hpp"

class StandOccupancy
{
public:
    bool reserve(
        const std::string& standId,
        const std::string& flightNumber,
        const TimePoint& start,
        const TimePoint& end
    );

    bool isAvailable(
        const std::string& standId,
        const TimePoint& start,
        const TimePoint& end
    ) const;

    const std::vector<StandReservation>& getReservations(
        const std::string& standId
    ) const;

private:
    std::unordered_map<
        std::string,
        std::vector<StandReservation>
    > reservations_;
};