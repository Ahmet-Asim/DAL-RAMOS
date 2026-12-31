#pragma once

#include <string>
#include <unordered_map>

#include "data/TaxiwayGeometryDataLoader.hpp"

class TaxiwayGeometryCatalogue
{
public:
    static TaxiwayGeometryCatalogue load(
        const std::string& filename
    );

    const TaxiwayGeometryDistance* find(
        const std::string& standId
    ) const;

private:
    std::unordered_map<
        std::string,
        TaxiwayGeometryDistance
    > distances_;
};
