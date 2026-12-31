#include "allocation/StandCatalogue.hpp"

void StandCatalogue::addStand(const Stand& stand)
{
    stands_.push_back(stand);
}

const std::vector<Stand>& StandCatalogue::getStands() const
{
    return stands_;
}