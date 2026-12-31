#pragma once

#include <vector>

#include "models/Stand.hpp"

class StandCatalogue
{
public:
    void addStand(const Stand& stand);

    const std::vector<Stand>& getStands() const;

private:
    std::vector<Stand> stands_;
};