#pragma once

#include <string>
#include <unordered_map>

#include "models/AircraftType.hpp"

class AircraftTypeCatalog
{
public:
    static AircraftTypeCatalog load(
        const std::string& filename
    );

    void add(
        const AircraftType& type
    );

    const AircraftType* find(
        const std::string& typeCode
    ) const;

private:
    std::unordered_map<
        std::string,
        AircraftType
    > types_;
};
