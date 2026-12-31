#pragma once

enum class FlightState
{
    SCHEDULED,
    ARRIVING,
    TAXIING_TO_STAND,
    PARKED,
    READY_FOR_DEPARTURE,
    TAXIING_TO_RUNWAY,
    DEPARTED
};
