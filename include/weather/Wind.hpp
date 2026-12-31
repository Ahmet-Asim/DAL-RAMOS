#pragma once

class Wind
{
public:
    Wind(
        double directionDegrees,
        double speedKnots
    );

    double getDirectionDegrees() const;
    double getSpeedKnots() const;

private:
    double directionDegrees_;
    double speedKnots_;
};
