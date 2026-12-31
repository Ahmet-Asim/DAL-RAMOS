#pragma once

#include "allocation/CompatibilityResult.hpp"

class AircraftType;
class Stand;

class CompatibilityEngine
{
public:
    CompatibilityResult check(
        const AircraftType& aircraft,
        const Stand& stand
    ) const;
};