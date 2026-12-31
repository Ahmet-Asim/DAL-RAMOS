#pragma once

#include <string>
#include <vector>

#include "data/TaxiwayNodeData.hpp"

class TaxiwayNodeDataLoader
{
public:
    static std::vector<TaxiwayNodeData> load(
        const std::string& filename
    );
};
