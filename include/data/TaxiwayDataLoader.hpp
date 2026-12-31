#pragma once

#include <string>

#include "graph/TaxiwayGraph.hpp"

class TaxiwayDataLoader
{
public:
    static TaxiwayGraph load(
        const std::string& filename
    );
};
