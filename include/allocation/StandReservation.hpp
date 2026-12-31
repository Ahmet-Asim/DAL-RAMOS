#pragma once

#include <string>

#include "models/TimePoint.hpp"

struct StandReservation
{
    std::string flightNumber;

    TimePoint start;
    TimePoint end;
};