#include "simulation/GlobalStandOptimizer.hpp"

#include "allocation/CompatibilityEngine.hpp"
#include "allocation/StandCatalogue.hpp"
#include "allocation/StandOccupancy.hpp"

#include "graph/StandRoutingEngine.hpp"
#include "models/Flight.hpp"
#include "models/Aircraft.hpp"
#include "models/Stand.hpp"

#include <algorithm>
#include <functional>
#include <limits>

namespace
{
    struct Option
    {
        std::string standId;
        double cost;
        bool routeValidated;
        std::vector<std::string> evidenceSources;
        TaxiRoute arrivalRoute;
        TaxiRoute departureRoute;
        std::optional<double> estimatedRoundTripMeters;
        std::string geometrySource;
    };

    struct Chosen
    {
        const Flight* flight;
        Option option;
    };

    bool overlaps(
        const Flight& first,
        const Flight& second
    )
    {
        return
            first.getArrival().toMinutes()
                < second.getDeparture().toMinutes()
            &&
            second.getArrival().toMinutes()
                < first.getDeparture().toMinutes();
    }

    bool conflictsWithInitialOccupancy(
        const Flight& flight,
        const std::string& standId,
        const StandOccupancy& occupancy
    )
    {
        for (const auto& reservation :
             occupancy.getReservations(standId))
        {
            if (flight.getArrival().toMinutes()
                    < reservation.end.toMinutes()
                &&
                reservation.start.toMinutes()
                    < flight.getDeparture().toMinutes())
            {
                return true;
            }
        }

        return false;
    }
}

GlobalOptimizationResult
GlobalStandOptimizer::optimize(
    const std::vector<const Flight*>& flights,
    const StandCatalogue& catalogue,
    const CompatibilityEngine& compatibilityEngine,
    const StandOccupancy& occupancy,
    const StandRoutingEngine& routingEngine,
    const std::string& arrivalStartNode,
    const std::string& departureEndNode
) const
{
    static const std::unordered_set<std::string> noClosedStands;

    return optimize(
        flights,
        catalogue,
        compatibilityEngine,
        occupancy,
        routingEngine,
        arrivalStartNode,
        departureEndNode,
        noClosedStands
    );
}

GlobalOptimizationResult
GlobalStandOptimizer::optimize(
    const std::vector<const Flight*>& flights,
    const StandCatalogue& catalogue,
    const CompatibilityEngine& compatibilityEngine,
    const StandOccupancy& occupancy,
    const StandRoutingEngine& routingEngine,
    const std::string& arrivalStartNode,
    const std::string& departureEndNode,
    const std::unordered_set<std::string>& closedStands
) const
{
    std::vector<const Flight*> ordered = flights;

    std::sort(
        ordered.begin(),
        ordered.end(),
        [](const Flight* first,
           const Flight* second)
        {
            if (first->getArrival().toMinutes() != second->getArrival().toMinutes())
            {
                return first->getArrival().toMinutes() < second->getArrival().toMinutes();
            }
            return first->getFlightNumber() < second->getFlightNumber();
        }
    );

    std::vector<std::vector<Option>> options;

    for (const Flight* flight : ordered)
    {
        std::vector<const Stand*> compatible;

        for (const auto& stand :
             catalogue.getStands())
        {
            if (closedStands.contains(
                    stand.getId()))
            {
                continue;
            }

            const auto result =
                compatibilityEngine.check(
                    flight->getAircraft().getType(),
                    stand
                );

            if (result.status ==
                CompatibilityStatus::Compatible)
            {
                compatible.push_back(&stand);
            }
        }

        const auto routes =
            routingEngine.evaluateRoundTrip(
                compatible,
                arrivalStartNode,
                departureEndNode
            );

        std::vector<Option> flightOptions;

        for (const auto& route : routes)
        {
            if (conflictsWithInitialOccupancy(
                    *flight,
                    route.standId,
                    occupancy))
            {
                continue;
            }

            std::vector<std::string> evidenceSources =
                route.arrivalRoute.evidenceSources;

            for (const auto& source :
                 route.departureRoute.evidenceSources)
            {
                if (std::find(
                        evidenceSources.begin(),
                        evidenceSources.end(),
                        source
                    ) == evidenceSources.end())
                {
                    evidenceSources.push_back(source);
                }
            }

            flightOptions.push_back({
                route.standId,
                route.totalCost,
                route.arrivalRoute.validated &&
                route.departureRoute.validated,
                evidenceSources,
                route.arrivalRoute,
                route.departureRoute,
                route.estimatedRoundTripMeters,
                route.geometrySource
            });
        }

        options.push_back(
            std::move(flightOptions)
        );
    }

    for (const auto& flightOptions : options)
    {
        if (flightOptions.empty())
        {
            return {};
        }
    }

    // Compare physical totals only when every feasible option has the same
    // complete geometry coverage. Missing estimates are never treated as zero.
    const bool useGeometryTieBreak = std::all_of(
        options.begin(), options.end(), [](const auto& flightOptions)
        {
            return std::all_of(flightOptions.begin(), flightOptions.end(),
                [](const auto& option)
                { return option.estimatedRoundTripMeters.has_value(); });
        }
    );
    for (auto& flightOptions : options)
    {
        std::sort(flightOptions.begin(), flightOptions.end(),
            [useGeometryTieBreak](const auto& first, const auto& second)
            {
                if (first.cost != second.cost)
                {
                    return first.cost < second.cost;
                }
                if (useGeometryTieBreak && first.estimatedRoundTripMeters !=
                                           second.estimatedRoundTripMeters)
                {
                    return first.estimatedRoundTripMeters < second.estimatedRoundTripMeters;
                }
                return first.standId < second.standId;
            });
    }

    // Optimistic remaining totals ignore conflicts and provide admissible bounds.
    std::vector<double> minimumRemainingCost(options.size() + 1, 0.0);
    std::vector<double> minimumRemainingDistance(options.size() + 1, 0.0);
    for (std::size_t index = options.size(); index > 0; --index)
    {
        const auto& flightOptions = options[index - 1];
        minimumRemainingCost[index - 1] = minimumRemainingCost[index] +
            flightOptions.front().cost;
        if (useGeometryTieBreak)
        {
            const auto nearest = std::min_element(flightOptions.begin(), flightOptions.end(),
                [](const auto& first, const auto& second)
                { return first.estimatedRoundTripMeters < second.estimatedRoundTripMeters; });
            minimumRemainingDistance[index - 1] = minimumRemainingDistance[index] +
                *nearest->estimatedRoundTripMeters;
        }
    }

    double bestCost =
        std::numeric_limits<double>::infinity();
    double bestDistance = std::numeric_limits<double>::infinity();

    std::vector<Chosen> current;
    std::vector<Chosen> best;

    std::function<void(
        std::size_t,
        double,
        double
    )> search;

    search =
        [&](std::size_t index,
            double cost,
            double estimatedDistance)
    {
        const double optimisticCost = cost + minimumRemainingCost[index];
        if (optimisticCost > bestCost ||
            (optimisticCost == bestCost &&
             (!useGeometryTieBreak ||
              estimatedDistance + minimumRemainingDistance[index] >= bestDistance)))
        {
            return;
        }

        if (index == ordered.size())
        {
            bestCost = cost;
            bestDistance = estimatedDistance;
            best = current;
            return;
        }

        const Flight* flight =
            ordered[index];

        for (const auto& option :
             options[index])
        {
            bool conflict = false;

            for (const auto& chosen : current)
            {
                if (chosen.option.standId ==
                        option.standId
                    &&
                    overlaps(
                        *flight,
                        *chosen.flight
                    ))
                {
                    conflict = true;
                    break;
                }
            }

            if (conflict)
            {
                continue;
            }

            current.push_back({
                flight,
                option
            });

            search(
                index + 1,
                cost + option.cost,
                estimatedDistance + option.estimatedRoundTripMeters.value_or(0.0)
            );

            current.pop_back();
        }
    };

    search(0, 0.0, 0.0);

    if (best.empty())
    {
        return {};
    }

    GlobalOptimizationResult result;

    result.found = true;
    result.totalCost = bestCost;
    result.geometryTieBreakUsed = useGeometryTieBreak;
    double estimatedTotalDistance = 0.0;
    bool completeSelectedGeometry = true;

    for (const auto& chosen : best)
    {
        result.schedule.push_back({
            chosen.flight->getFlightNumber(),
            true,
            chosen.option.standId,
            chosen.option.cost,
            chosen.option.routeValidated,
            chosen.option.evidenceSources,
            chosen.option.routeValidated
                ? "Globally optimized validated route"
                : "Globally optimized provisional route",
            chosen.option.arrivalRoute,
            chosen.option.departureRoute,
            chosen.option.estimatedRoundTripMeters,
            chosen.option.geometrySource
        });
        if (chosen.option.estimatedRoundTripMeters)
        {
            estimatedTotalDistance += *chosen.option.estimatedRoundTripMeters;
        }
        else
        {
            completeSelectedGeometry = false;
        }
    }

    if (completeSelectedGeometry)
    {
        result.estimatedTotalDistanceMeters = estimatedTotalDistance;
    }

    return result;
}
