#include "allocation/StandOccupancy.hpp"

#include <algorithm>

bool StandOccupancy::isAvailable(
    const std::string& standId,
    const TimePoint& start,
    const TimePoint& end
) const
{
    const int newStart = start.toMinutes();
    const int newEnd = end.toMinutes();

    if (newStart >= newEnd)
    {
        return false;
    }

    auto it = reservations_.find(standId);

    if (it == reservations_.end())
    {
        return true;
    }

    for (const auto& reservation : it->second)
    {
        const int existingStart =
            reservation.start.toMinutes();

        const int existingEnd =
            reservation.end.toMinutes();

        const bool overlaps =
            newStart < existingEnd &&
            existingStart < newEnd;

        if (overlaps)
        {
            return false;
        }
    }

    return true;
}

bool StandOccupancy::reserve(
    const std::string& standId,
    const std::string& flightNumber,
    const TimePoint& start,
    const TimePoint& end
)
{
    if (!isAvailable(standId, start, end))
    {
        return false;
    }

    reservations_[standId].push_back(
        StandReservation{
            flightNumber,
            start,
            end
        }
    );

    auto& reservations = reservations_[standId];

    std::sort(
        reservations.begin(),
        reservations.end(),
        [](const StandReservation& a,
           const StandReservation& b)
        {
            return a.start.toMinutes()
                 < b.start.toMinutes();
        }
    );

    return true;
}

const std::vector<StandReservation>&
StandOccupancy::getReservations(
    const std::string& standId
) const
{
    static const std::vector<StandReservation> empty;

    auto it = reservations_.find(standId);

    if (it == reservations_.end())
    {
        return empty;
    }

    return it->second;
}