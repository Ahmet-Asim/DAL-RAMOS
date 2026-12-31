#pragma once

#include <string>

#include "weather/Wind.hpp"

class WindDataLoader
{
public:
    static Wind load(
        const std::string& filename
    );
};
