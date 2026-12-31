#include "models/Runway.hpp"

#include <utility>

Runway::Runway(
    std::string id,
    double length
)
    : id_(std::move(id)),
      length_(length)
{
}

const std::string& Runway::getId() const
{
    return id_;
}

double Runway::getLength() const
{
    return length_;
}