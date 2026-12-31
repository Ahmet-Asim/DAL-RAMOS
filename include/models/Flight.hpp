#pragma once

#include <string>

#include "models/TimePoint.hpp"

class Aircraft;

class Flight
{
public:
    Flight(
        std::string flightNumber,
        std::string airline,
        const Aircraft& aircraft,
        TimePoint arrival,
        TimePoint departure
    );

    const std::string& getFlightNumber() const;
    const std::string& getAirline() const;

    const Aircraft& getAircraft() const;

    const TimePoint& getArrival() const;
    const TimePoint& getDeparture() const;

    const TimePoint& getScheduledArrival() const;
    const TimePoint& getScheduledDeparture() const;

    int getDelayMinutes() const;

    void applyDelay(int minutes);

    void clearDelay();

private:
    std::string flightNumber_;
    std::string airline_;

    const Aircraft& aircraft_;

    TimePoint scheduledArrival_;
    TimePoint scheduledDeparture_;

    TimePoint arrival_;
    TimePoint departure_;

    int delayMinutes_ = 0;
};
