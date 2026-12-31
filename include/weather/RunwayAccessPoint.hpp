#pragma once

#include <string>

struct RunwayAccessPoint
{
    std::string runway;
    std::string operation;
    std::string taxiNode;
    bool validated;
};
