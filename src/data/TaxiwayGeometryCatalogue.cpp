#include "data/TaxiwayGeometryCatalogue.hpp"

#include <stdexcept>

TaxiwayGeometryCatalogue
TaxiwayGeometryCatalogue::load(
    const std::string& filename
)
{
    TaxiwayGeometryCatalogue catalogue;

    const auto records =
        TaxiwayGeometryDataLoader::load(
            filename
        );

    for (const auto& record : records)
    {
        const auto [it, inserted] =
            catalogue.distances_.emplace(
                record.standId,
                record
            );

        if (!inserted)
        {
            throw std::runtime_error(
                "Duplicate geometry distance for stand: " +
                record.standId
            );
        }
    }

    return catalogue;
}

const TaxiwayGeometryDistance*
TaxiwayGeometryCatalogue::find(
    const std::string& standId
) const
{
    const auto it =
        distances_.find(standId);

    if (it == distances_.end())
    {
        return nullptr;
    }

    return &it->second;
}
