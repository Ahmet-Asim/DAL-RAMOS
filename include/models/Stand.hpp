#pragma once

#include <string>
#include <vector>

#include "models/GeoCoordinate.hpp"

class Stand
{
public:
    Stand(
        std::string id,
        std::string apronId,
        std::vector<std::string> allowedAircraftTypes,
        GeoCoordinate coordinate
    );

    const std::string& getId() const;
    const std::string& getApronId() const;

    const std::vector<std::string>& getAllowedAircraftTypes() const;

    bool allowsAircraftType(
        const std::string& aircraftType
    ) const;

    const GeoCoordinate& getCoordinate() const;

private:
    std::string id_;
    std::string apronId_;

    std::vector<std::string> allowedAircraftTypes_;

    GeoCoordinate coordinate_;
};