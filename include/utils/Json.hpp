#pragma once

#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "graph/TaxiRoute.hpp"

// Small, shared JSON writer for the CLI and persisted route records.
namespace Json
{
inline std::string quote(const std::string& value)
{
    std::ostringstream out;
    out << '"';
    for (const unsigned char character : value)
    {
        switch (character)
        {
            case '"': out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default:
                if (character < 0x20)
                    out << "\\u" << std::hex << std::setw(4)
                        << std::setfill('0') << static_cast<int>(character)
                        << std::dec;
                else
                    out << static_cast<char>(character);
        }
    }
    out << '"';
    return out.str();
}

inline std::string strings(const std::vector<std::string>& values)
{
    std::string result = "[";
    for (std::size_t index = 0; index < values.size(); ++index)
    {
        if (index) result += ',';
        result += quote(values[index]);
    }
    return result + ']';
}

inline std::string number(const std::optional<double>& value)
{
    if (!value) return "null";
    std::ostringstream out;
    out << std::setprecision(12) << *value;
    return out.str();
}

inline std::string route(const TaxiRoute& value)
{
    std::ostringstream out;
    out << std::boolalpha << std::setprecision(12)
        << "{\"found\":" << value.found
        << ",\"validated\":" << value.validated
        << ",\"operational_cost\":" << value.cost
        << ",\"estimated_physical_distance_m\":"
        << number(value.estimatedPhysicalDistanceMeters)
        << ",\"geometry_source\":" << quote(value.geometrySource)
        << ",\"geometry_validated\":" << value.geometryValidated
        << ",\"nodes\":" << strings(value.nodes)
        << ",\"evidence_sources\":" << strings(value.evidenceSources)
        << '}';
    return out.str();
}
}
