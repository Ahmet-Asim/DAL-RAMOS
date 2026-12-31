#include "models/Flight.hpp"

#include "models/Aircraft.hpp"
#include "models/TimePoint.hpp"

#include <stdexcept>
#include <utility>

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
                "Flight time must remain within the same day"
            );
        }

        return TimePoint(
            total / 60,
            total % 60
        );
    }
}

Flight::Flight(
    std::string flightNumber,
    std::string airline,
    const Aircraft& aircraft,
    TimePoint arrival,
    TimePoint departure
)
    : flightNumber_(std::move(flightNumber)),
      airline_(std::move(airline)),
      aircraft_(aircraft),
      scheduledArrival_(arrival),
      scheduledDeparture_(departure),
      arrival_(arrival),
      departure_(departure)
{
}

const std::string& Flight::getFlightNumber() const
{
    return flightNumber_;
}

const std::string& Flight::getAirline() const
{
    return airline_;
}

const Aircraft& Flight::getAircraft() const
{
    return aircraft_;
}

const TimePoint& Flight::getArrival() const
{
    return arrival_;
}

const TimePoint& Flight::getDeparture() const
{
    return departure_;
}

const TimePoint& Flight::getScheduledArrival() const
{
    return scheduledArrival_;
}

const TimePoint& Flight::getScheduledDeparture() const
{
    return scheduledDeparture_;
}

int Flight::getDelayMinutes() const
{
    return delayMinutes_;
}

void Flight::applyDelay(int minutes)
{
    if (minutes < 0)
    {
        throw std::invalid_argument(
            "Delay cannot be negative"
        );
    }

    if (minutes > 24 * 60 - delayMinutes_)
        throw std::invalid_argument("Flight time must remain within the same day");
    const int newDelay = delayMinutes_ + minutes;
    const TimePoint newArrival = shiftTime(scheduledArrival_, newDelay);
    const TimePoint newDeparture = shiftTime(scheduledDeparture_, newDelay);
    delayMinutes_ = newDelay;
    arrival_ = newArrival;
    departure_ = newDeparture;
}

void Flight::clearDelay()
{
    delayMinutes_ = 0;

    arrival_ =
        scheduledArrival_;

    departure_ =
        scheduledDeparture_;
}
