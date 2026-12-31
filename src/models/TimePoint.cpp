#include "models/TimePoint.hpp"

TimePoint::TimePoint(int hour, int minute)
    : hour_(hour),
      minute_(minute)
{
}

int TimePoint::getHour() const
{
    return hour_;
}

int TimePoint::getMinute() const
{
    return minute_;
}

int TimePoint::toMinutes() const
{
    return hour_ * 60 + minute_;
}