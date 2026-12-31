#include "models/Aircraft.hpp"
#include "models/AircraftType.hpp"

#include <utility>

Aircraft::Aircraft(
    std::string registration,
    const AircraftType& type
)
    : registration_(std::move(registration)),
      type_(type)
{
}

const std::string& Aircraft::getRegistration() const
{
    return registration_;
}

const AircraftType& Aircraft::getType() const
{
    return type_;
}