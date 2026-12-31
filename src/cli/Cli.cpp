#include "cli/Cli.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

#include "data/FlightDataLoader.hpp"
#include "data/OccupancyDataLoader.hpp"
#include "data/WindDataLoader.hpp"

#include "models/Flight.hpp"

#include "simulation/AirportOperationsSystem.hpp"
#include "utils/Json.hpp"

namespace
{
    void printUsage()
    {
        std::cout
            << "Usage:\n"
            << "  ./build/esb_ramos\n"
            << "  ./build/esb_ramos close-stand <stand>\n"
            << "  ./build/esb_ramos open-stand <stand>\n"
            << "  ./build/esb_ramos delay-flight <flight> <minutes>\n"
            << "  ./build/esb_ramos block-taxiway <from> <to>\n"
            << "  ./build/esb_ramos unblock-taxiway <from> <to>\n"
            << "  ./build/esb_ramos advance <minutes>\n"
            << "  ./build/esb_ramos reset\n"
            << "  ./build/esb_ramos normal\n"
            << "  ./build/esb_ramos live\n";
    }

    void printOptimization(
        const GlobalOptimizationResult& result
    )
    {
        std::cout
            << "\n===== GLOBAL OPTIMIZATION =====\n";

        if (!result.found)
        {
            std::cout
                << "No feasible global plan found\n";
            return;
        }

        std::cout
            << "Total cost: "
            << result.totalCost << " operational units"
            << "\nEstimated total round-trip distance: "
            << Json::number(result.estimatedTotalDistanceMeters)
            << " m (PROVISIONAL; null = unavailable)\n";

        for (const auto& entry :
             result.schedule)
        {
            std::cout
                << entry.flightNumber
                << " -> Stand "
                << entry.standId
                << " | Cost: "
                << entry.cost
                << " | Route: "
                << (entry.routeValidated
                    ? "VALIDATED"
                    : "PROVISIONAL")
                << '\n';

            std::cout << "  Estimated round-trip: " << Json::number(entry.estimatedRoundTripMeters)
                      << " m | Source: " << (entry.geometrySource.empty() ? "UNAVAILABLE" : entry.geometrySource) << '\n'
                      << "  Arrival path: " << Json::strings(entry.arrivalRoute.nodes) << '\n'
                      << "  Departure path: " << Json::strings(entry.departureRoute.nodes) << '\n';

            if (!entry.evidenceSources.empty())
            {
                std::cout
                    << "  Evidence: ";

                for (std::size_t i = 0;
                     i < entry.evidenceSources.size();
                     ++i)
                {
                    if (i > 0)
                    {
                        std::cout
                            << ", ";
                    }

                    std::cout
                        << entry.evidenceSources[i];
                }

                std::cout
                    << '\n';
            }
        }
    }

    void printSystemInfo(
        const AirportOperationsSystem& system,
        const FlightScenario& scenario
    )
    {
        std::cout
            << "========== DAL-RAMOS ==========\n";

        std::cout
            << "Parking positions: "
            << system.getStandCatalogue()
                   .getStands()
                   .size()
            << '\n';

        std::cout
            << "Selected runway: RWY "
            << system.getSelectedRunway().designator
            << " ("
            << system.getSelectedRunway().headingDegrees
            << " deg)\n";

        std::cout
            << "Flights loaded: "
            << scenario.getFlights().size()
            << '\n';
    }

    FlightScenario loadScenario(
        AirportOperationsSystem& system
    )
    {
        FlightScenario scenario =
            FlightDataLoader::load(
                "data/flights/sample_schedule.csv",
                "data/aircraft/aircraft_types.csv"
            );

        for (const Flight* flight :
             scenario.getFlights())
        {
            system.addFlight(*flight);
        }

        return scenario;
    }

    int parseInteger(
        const std::string& value
    )
    {
        std::size_t processed = 0;

        const int result =
            std::stoi(
                value,
                &processed
            );

        if (processed != value.size())
        {
            throw std::invalid_argument(
                "Invalid integer: " + value
            );
        }

        return result;
    }

    void printTime(
        const TimePoint& time
    )
    {
        std::cout
            << time.getHour()
            << ':';

        if (time.getMinute() < 10)
        {
            std::cout
                << '0';
        }

        std::cout
            << time.getMinute();
    }

    void printFlight(
        const Flight& flight
    )
    {
        std::cout
            << "\nFlight: "
            << flight.getFlightNumber()
            << '\n';

        std::cout
            << "Scheduled: ";

        printTime(
            flight.getScheduledArrival()
        );

        std::cout
            << " -> ";

        printTime(
            flight.getScheduledDeparture()
        );

        std::cout
            << '\n';

        std::cout
            << "Actual:    ";

        printTime(
            flight.getArrival()
        );

        std::cout
            << " -> ";

        printTime(
            flight.getDeparture()
        );

        std::cout
            << '\n';

        std::cout
            << "Delay: "
            << flight.getDelayMinutes()
            << " min\n";
    }

    void printFlightStates(
        const AirportOperationsSystem& system,
        const FlightScenario& scenario
    )
    {
        const TimePoint& now =
            system.getSimulationTime();

        std::cout
            << "\nSimulation time: ";

        printTime(now);

        std::cout
            << '\n';

        for (const Flight* flight :
             scenario.getFlights())
        {
            std::cout
                << flight->getFlightNumber()
                << " | ";

            switch (
                system.getFlightState(
                    flight->getFlightNumber()
                )
            )
            {
                case FlightState::SCHEDULED:
                    std::cout
                        << "SCHEDULED";
                    break;

                case FlightState::ARRIVING:
                    std::cout
                        << "ARRIVING";
                    break;

                case FlightState::TAXIING_TO_STAND:
                    std::cout
                        << "TAXIING_TO_STAND";
                    break;

                case FlightState::PARKED:
                    std::cout
                        << "PARKED";
                    break;

                case FlightState::READY_FOR_DEPARTURE:
                    std::cout
                        << "READY_FOR_DEPARTURE";
                    break;

                case FlightState::TAXIING_TO_RUNWAY:
                    std::cout
                        << "TAXIING_TO_RUNWAY";
                    break;

                case FlightState::DEPARTED:
                    std::cout
                        << "DEPARTED";
                    break;
            }

            std::cout
                << '\n';
        }
    }
    const char* stateName(FlightState state)
    {
        switch (state)
        {
            case FlightState::SCHEDULED: return "SCHEDULED";
            case FlightState::ARRIVING: return "ARRIVING";
            case FlightState::TAXIING_TO_STAND: return "TAXIING_TO_STAND";
            case FlightState::PARKED: return "PARKED";
            case FlightState::READY_FOR_DEPARTURE: return "READY_FOR_DEPARTURE";
            case FlightState::TAXIING_TO_RUNWAY: return "TAXIING_TO_RUNWAY";
            case FlightState::DEPARTED: return "DEPARTED";
        }
        return "UNKNOWN";
    }

    void printLiveJson(const AirportOperationsSystem& system, const FlightScenario& scenario)
    {
        const auto& now = system.getSimulationTime();
        std::cout << std::boolalpha << std::setprecision(12)
                  << "{\"mode\":\"simulation\",\"simulation_time\":\""
                  << std::setw(2) << std::setfill('0') << now.getHour() << ':'
                  << std::setw(2) << now.getMinute()
                  << "\",\"simulation_minutes\":" << now.toMinutes()
                  << ",\"selected_runway\":" << Json::quote(system.getSelectedRunway().designator)
                  << ",\"flights\":[";
        const auto& flights = scenario.getFlights();
        for (std::size_t i = 0; i < flights.size(); ++i)
        {
            // The system owns restored delays; the source CSV scenario is unchanged.
            const auto& flight = *system.findFlight(flights[i]->getFlightNumber());
            if (i) std::cout << ',';
            std::cout << "{\"flight\":" << Json::quote(flight.getFlightNumber())
                      << ",\"airline\":" << Json::quote(flight.getAirline())
                      << ",\"aircraft\":" << Json::quote(flight.getAircraft().getType().getTypeCode())
                      << ",\"arrival\":" << flight.getArrival().toMinutes()
                      << ",\"departure\":" << flight.getDeparture().toMinutes()
                      << ",\"delay_minutes\":" << flight.getDelayMinutes()
                      << ",\"state\":" << Json::quote(stateName(system.getFlightState(flight.getFlightNumber())))
                      << '}';
        }
        std::cout << "],\"stands\":[";
        const auto& stands = system.getStandCatalogue().getStands();
        for (std::size_t i = 0; i < stands.size(); ++i)
        {
            const auto& stand = stands[i];
            if (i) std::cout << ',';
            std::cout << "{\"stand_id\":" << Json::quote(stand.getId())
                      << ",\"apron_id\":" << Json::quote(stand.getApronId())
                      << ",\"latitude\":" << stand.getCoordinate().latitude
                      << ",\"longitude\":" << stand.getCoordinate().longitude
                      << ",\"source\":\"AIP_CHART_COORDINATE\""
                      << ",\"allowed_aircraft_types\":" << Json::strings(stand.getAllowedAircraftTypes())
                      << ",\"closed\":" << system.isStandClosed(stand.getId())
                      << ",\"initial_occupancy\":[";
            const auto& reservations = system.getOccupancy().getReservations(stand.getId());
            for (std::size_t j = 0; j < reservations.size(); ++j)
            {
                if (j) std::cout << ',';
                std::cout << "{\"flight\":" << Json::quote(reservations[j].flightNumber)
                          << ",\"start\":" << reservations[j].start.toMinutes()
                          << ",\"end\":" << reservations[j].end.toMinutes() << '}';
            }
            std::cout << "]}";
        }
        std::cout << "]}\n";
    }
}


int Cli::run(
    int argc,
    char* argv[]
)
{
    try
    {
        const std::string command =
            argc >= 2
                ? argv[1]
                : "normal";

        if (command == "help")
        {
            printUsage();
            return 0;
        }

        const Wind wind =
            WindDataLoader::load(
                "data/weather/current.csv"
            );

        const char* databasePath = std::getenv("DAL_RAMOS_DB");
        AirportOperationsSystem system(wind, databasePath ? databasePath : "dal_ramos.db");

        if ((command == "normal" || command == "live" || command == "reset") && argc > 2)
            throw std::invalid_argument("Unexpected command arguments");

        if (command == "reset")
        {
            system.resetSimulation(
                14 * 60 + 20
            );

            std::cout
                << "DAL-RAMOS RESET COMPLETE\n"
                << "Simulation time: 14:20\n";

            return 0;
        }

        OccupancyDataLoader::load(
            "data/occupancy/initial_occupancy.csv",
            system.getOccupancy()
        );

        const FlightScenario scenario =
            loadScenario(system);

        if (command != "live")
        {
            printSystemInfo(
                system,
                scenario
            );
        }
        if (command == "live")
        {
            printLiveJson(
                system,
                scenario
            );

            return 0;
        }

        if (command == "normal")
        {
            printOptimization(
                system.runGlobalOptimization()
            );

            return 0;
        }

        if (command == "close-stand")
        {
            if (argc != 3)
            {
                throw std::invalid_argument(
                    "Usage: close-stand <stand>"
                );
            }

            const std::string standId =
                argv[2];

            if (!system.closeStand(standId))
            {
                throw std::runtime_error(
                    "Could not close stand: " +
                    standId
                );
            }

            std::cout
                << "\nSTAND "
                << standId
                << " CLOSED\n";

            printOptimization(
                system.runGlobalOptimization()
            );

            return 0;
        }

        if (command == "open-stand")
        {
            if (argc != 3)
            {
                throw std::invalid_argument(
                    "Usage: open-stand <stand>"
                );
            }

            const std::string standId =
                argv[2];

            if (!system.openStand(standId))
            {
                throw std::runtime_error(
                    "Could not open stand: " +
                    standId
                );
            }

            std::cout
                << "\nSTAND "
                << standId
                << " OPENED\n";

            printOptimization(
                system.runGlobalOptimization()
            );

            return 0;
        }

        if (command == "delay-flight")
        {
            if (argc != 4)
            {
                throw std::invalid_argument(
                    "Usage: delay-flight <flight> <minutes>"
                );
            }

            const std::string flightNumber =
                argv[2];

            const int minutes =
                parseInteger(argv[3]);

            if (!system.delayFlight(
                    flightNumber,
                    minutes))
            {
                throw std::runtime_error(
                    "Could not delay flight: " +
                    flightNumber
                );
            }

            const Flight* flight =
                system.findFlight(
                    flightNumber
                );

            std::cout
                << "\nFLIGHT DELAYED\n";

            if (flight != nullptr)
            {
                printFlight(*flight);
            }

            printOptimization(
                system.runGlobalOptimization()
            );

            return 0;
        }

        if (command == "block-taxiway")
        {
            if (argc != 4)
            {
                throw std::invalid_argument(
                    "Usage: block-taxiway <from> <to>"
                );
            }

            const std::string from =
                argv[2];

            const std::string to =
                argv[3];

            if (!system.blockTaxiway(
                    from,
                    to))
            {
                throw std::runtime_error(
                    "Could not block taxiway: " +
                    from + " -> " + to
                );
            }

            std::cout
                << "\nTAXIWAY BLOCKED: "
                << from
                << " <-> "
                << to
                << '\n';

            printOptimization(
                system.runGlobalOptimization()
            );

            return 0;
        }

        if (command == "unblock-taxiway")
        {
            if (argc != 4)
            {
                throw std::invalid_argument(
                    "Usage: unblock-taxiway <from> <to>"
                );
            }

            const std::string from =
                argv[2];

            const std::string to =
                argv[3];

            if (!system.unblockTaxiway(
                    from,
                    to))
            {
                throw std::runtime_error(
                    "Could not unblock taxiway: " +
                    from + " -> " + to
                );
            }

            std::cout
                << "\nTAXIWAY OPENED: "
                << from
                << " <-> "
                << to
                << '\n';

            printOptimization(
                system.runGlobalOptimization()
            );

            return 0;
        }

        if (command == "advance")
        {
            if (argc != 3)
            {
                throw std::invalid_argument(
                    "Usage: advance <minutes>"
                );
            }

            const int minutes =
                parseInteger(argv[2]);

            system.advanceSimulation(
                minutes
            );

            printFlightStates(
                system,
                scenario
            );

            return 0;
        }

        throw std::invalid_argument(
            "Unknown command: " +
            command
        );
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "ERROR: "
            << error.what()
            << '\n';

        return 1;
    }
}
