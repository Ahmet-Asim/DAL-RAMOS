#include "models/Stand.hpp"

#include <algorithm>
#include <utility>

Stand::Stand(
    std::string id,
    std::string apronId,
    std::vector<std::string> allowedAircraftTypes,
    GeoCoordinate coordinate
)
    : id_(std::move(id)),
      apronId_(std::move(apronId)),
      allowedAircraftTypes_(std::move(allowedAircraftTypes)),
      coordinate_(coordinate)
{
}

const std::string& Stand::getId() const
{
    return id_;
}

const std::string& Stand::getApronId() const
{
    return apronId_;
}

const std::vector<std::string>&
Stand::getAllowedAircraftTypes() const
{
    return allowedAircraftTypes_;
}

bool Stand::allowsAircraftType(
    const std::string& aircraftType
) const
{
    return std::find(
        allowedAircraftTypes_.begin(),
        allowedAircraftTypes_.end(),
        aircraftType
    ) != allowedAircraftTypes_.end();
}

const GeoCoordinate& Stand::getCoordinate() const
{
    return coordinate_;
}