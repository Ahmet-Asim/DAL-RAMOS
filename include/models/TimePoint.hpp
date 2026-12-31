#pragma once

class TimePoint
{
public:
    TimePoint(int hour, int minute);

    int getHour() const;
    int getMinute() const;

    int toMinutes() const;

private:
    int hour_;
    int minute_;
};