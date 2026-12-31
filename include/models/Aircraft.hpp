#pragma once

#include <string>

class AircraftType;

class Aircraft
{
public:
    Aircraft(
        std::string registration,
        const AircraftType& type
    );

    const std::string& getRegistration() const;
    const AircraftType& getType() const;

private:
    std::string registration_;
    const AircraftType& type_;
};