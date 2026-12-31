#include "models/AircraftType.hpp"

#include <utility>

AircraftType::AircraftType(
    std::string typeCode,
    std::string name,
    double length,
    double wingspan
)
    : typeCode_(std::move(typeCode)),
      name_(std::move(name)),
      length_(length),
      wingspan_(wingspan)
{
}

const std::string& AircraftType::getTypeCode() const
{
    return typeCode_;
}

const std::string& AircraftType::getName() const
{
    return name_;
}

double AircraftType::getLength() const
{
    return length_;
}

double AircraftType::getWingspan() const
{
    return wingspan_;
}