#include "data/CoordinateParser.hpp"

#include <regex>
#include <stdexcept>

namespace
{
    double dmsToDecimal(
        const std::smatch& match
    )
    {
        const double degrees = std::stod(match[1].str());
        const double minutes = std::stod(match[2].str());
        const double seconds = std::stod(match[3].str());

        const char direction = match[4].str()[0];

        if (minutes >= 60.0 || seconds >= 60.0)
        {
            throw std::invalid_argument(
                "Invalid DMS coordinate"
            );
        }

        double decimal =
            degrees +
            minutes / 60.0 +
            seconds / 3600.0;

        if (direction == 'S' || direction == 'W')
        {
            decimal = -decimal;
        }

        return decimal;
    }
}

GeoCoordinate CoordinateParser::parse(
    const std::string& latitude,
    const std::string& longitude
)
{
    const std::regex pattern(
        R"coord(^([0-9]+)°([0-9]+)'([0-9]+(?:\.[0-9]+)?)"([NSEW])$)coord"
    );

    std::smatch latMatch;
    std::smatch lonMatch;

    if (!std::regex_match(
            latitude,
            latMatch,
            pattern))
    {
        throw std::invalid_argument(
            "Invalid latitude: " + latitude
        );
    }

    if (!std::regex_match(
            longitude,
            lonMatch,
            pattern))
    {
        throw std::invalid_argument(
            "Invalid longitude: " + longitude
        );
    }

    return {
        dmsToDecimal(latMatch),
        dmsToDecimal(lonMatch)
    };
}
