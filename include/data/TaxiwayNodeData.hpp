#pragma once

#include <string>

struct TaxiwayNodeData
{
    std::string id;
    std::string type;
    double latitude = 0.0;
    double longitude = 0.0;
    bool validated = false;
    std::string source;
};
