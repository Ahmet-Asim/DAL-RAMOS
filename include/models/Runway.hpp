#pragma once

#include <string>

class Runway
{
public:
    Runway(
        std::string id,
        double length
    );

    const std::string& getId() const;
    double getLength() const;

private:
    std::string id_;
    double length_;
};