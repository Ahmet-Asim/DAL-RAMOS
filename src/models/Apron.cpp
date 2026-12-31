#include "models/Apron.hpp"

#include <utility>

Apron::Apron(
    std::string id,
    std::string name
)
    : id_(std::move(id)),
      name_(std::move(name))
{
}

const std::string& Apron::getId() const
{
    return id_;
}

const std::string& Apron::getName() const
{
    return name_;
}