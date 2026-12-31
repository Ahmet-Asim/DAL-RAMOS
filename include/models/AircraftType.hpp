#pragma once

#include <string>

class AircraftType
{
public:
    AircraftType(
        std::string typeCode,
        std::string name,
        double length,
        double wingspan
    );

    const std::string& getTypeCode() const;
    const std::string& getName() const;

    double getLength() const;
    double getWingspan() const;

private:
    std::string typeCode_;
    std::string name_;

    double length_;
    double wingspan_;
};