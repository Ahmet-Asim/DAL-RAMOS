#include "data/TaxiwayGeometryDataLoader.hpp"

#include <charconv>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <unordered_set>

namespace
{
    constexpr const char* geometryHeader =
        "group,stand_id,runway_corridor_m,connector_m,stand_branch_m,"
        "one_way_m,round_trip_m,validated,source";

    // Components and totals were independently rounded to two decimal places.
    constexpr double roundingToleranceMeters = 0.02;

    std::vector<std::string> splitRow(const std::string& line)
    {
        std::vector<std::string> fields;
        std::size_t start = 0;
        while (true)
        {
            const auto end = line.find(',', start);
            fields.push_back(line.substr(start, end - start));
            if (end == std::string::npos)
            {
                return fields;
            }
            start = end + 1;
        }
    }

    double parseDistance(const std::string& text, const std::string& context)
    {
        double value = 0.0;
        const auto result = std::from_chars(
            text.data(), text.data() + text.size(), value,
            std::chars_format::general
        );
        if (result.ec != std::errc{} ||
            result.ptr != text.data() + text.size() ||
            !std::isfinite(value))
        {
            throw std::runtime_error("Invalid geometry number " + context);
        }
        return value;
    }

    bool totalsAgree(double total, double components)
    {
        return std::isfinite(components) &&
            std::abs(total - components) <= roundingToleranceMeters + 1e-9;
    }
}

std::vector<TaxiwayGeometryDistance>
TaxiwayGeometryDataLoader::load(const std::string& filename)
{
    std::ifstream file(filename);
    if (!file.is_open())
    {
        throw std::runtime_error(
            "Could not open taxiway geometry file: " + filename
        );
    }

    std::string line;
    if (!std::getline(file, line))
    {
        throw std::runtime_error("Taxiway geometry file is empty: " + filename);
    }
    if (!line.empty() && line.back() == '\r')
    {
        line.pop_back();
    }
    if (line != geometryHeader)
    {
        throw std::runtime_error("Invalid taxiway geometry header: " + filename);
    }

    std::vector<TaxiwayGeometryDistance> result;
    std::unordered_set<std::string> standIds;
    std::size_t lineNumber = 1;
    while (std::getline(file, line))
    {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        if (line.empty())
        {
            continue;
        }

        const auto fields = splitRow(line);
        const std::string context = filename + ":" + std::to_string(lineNumber);
        if (fields.size() != 9)
        {
            throw std::runtime_error("Invalid geometry column count: " + context);
        }
        for (const auto& field : fields)
        {
            if (field.empty() || field.find_first_of(" \t\r\n\"") != std::string::npos)
            {
                throw std::runtime_error("Invalid geometry field: " + context);
            }
        }
        if (fields[0] != "A1" && fields[0] != "B1")
        {
            throw std::runtime_error("Unknown geometry group: " + context);
        }
        if (!standIds.insert(fields[1]).second)
        {
            throw std::runtime_error(
                "Duplicate geometry distance for stand: " + fields[1]
            );
        }

        TaxiwayGeometryDistance record;
        record.group = fields[0];
        record.standId = fields[1];
        record.runwayCorridorMeters = parseDistance(fields[2], context);
        record.connectorMeters = parseDistance(fields[3], context);
        record.standBranchMeters = parseDistance(fields[4], context);
        record.oneWayMeters = parseDistance(fields[5], context);
        record.roundTripMeters = parseDistance(fields[6], context);
        if (record.runwayCorridorMeters <= 0.0 ||
            record.connectorMeters < 0.0 ||
            record.standBranchMeters <= 0.0 ||
            record.oneWayMeters <= 0.0 ||
            record.roundTripMeters <= 0.0)
        {
            throw std::runtime_error("Invalid geometry distance: " + context);
        }
        if (!totalsAgree(
                record.oneWayMeters,
                record.runwayCorridorMeters + record.connectorMeters +
                    record.standBranchMeters) ||
            !totalsAgree(record.roundTripMeters, 2.0 * record.oneWayMeters))
        {
            throw std::runtime_error("Inconsistent geometry totals: " + context);
        }
        if (fields[7] != "true" && fields[7] != "false")
        {
            throw std::runtime_error("Invalid geometry validation flag: " + context);
        }
        record.validated = fields[7] == "true";
        record.source = fields[8];
        if (record.validated && record.source.starts_with("ESTIMATED"))
        {
            throw std::runtime_error(
                "Estimated geometry cannot be validated: " + context
            );
        }
        result.push_back(std::move(record));
    }
    if (result.empty())
    {
        throw std::runtime_error("Taxiway geometry file has no records: " + filename);
    }
    return result;
}
