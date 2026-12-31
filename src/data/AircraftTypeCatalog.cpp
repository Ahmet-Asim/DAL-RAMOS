#include "data/AircraftTypeCatalog.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

AircraftTypeCatalog AircraftTypeCatalog::load(
    const std::string& filename
)
{
    std::ifstream file(filename);

    if (!file.is_open())
    {
        throw std::runtime_error(
            "Could not open aircraft type file: " + filename
        );
    }

    AircraftTypeCatalog catalog;

    std::string line;

    // CSV header
    std::getline(file, line);

    while (std::getline(file, line))
    {
        if (line.empty())
        {
            continue;
        }

        std::stringstream stream(line);

        std::string typeCode;
        std::string name;
        std::string length;
        std::string wingspan;

        std::getline(stream, typeCode, ',');
        std::getline(stream, name, ',');
        std::getline(stream, length, ',');
        std::getline(stream, wingspan, ',');

        if (typeCode.empty() ||
            name.empty() ||
            length.empty() ||
            wingspan.empty())
        {
            throw std::runtime_error(
                "Invalid aircraft type row: " + line
            );
        }

        AircraftType type(
            typeCode,
            name,
            std::stod(length),
            std::stod(wingspan)
        );

        catalog.add(type);
    }

    return catalog;
}

void AircraftTypeCatalog::add(
    const AircraftType& type
)
{
    types_.insert_or_assign(
        type.getTypeCode(),
        type
    );
}

const AircraftType*
AircraftTypeCatalog::find(
    const std::string& typeCode
) const
{
    const auto it = types_.find(typeCode);

    if (it == types_.end())
    {
        return nullptr;
    }

    return &it->second;
}
