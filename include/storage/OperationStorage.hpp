#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

class FlightScenario;
struct GlobalOptimizationResult;

struct sqlite3;

class OperationStorage
{
public:
    explicit OperationStorage(
        const std::string& filename
    );

    ~OperationStorage();

    OperationStorage(const OperationStorage&) = delete;
    OperationStorage& operator=(const OperationStorage&) = delete;
    OperationStorage(OperationStorage&&) = delete;
    OperationStorage& operator=(OperationStorage&&) = delete;

    void initialize();

    void saveOptimization(
        const FlightScenario& scenario,
        const GlobalOptimizationResult& result,
        const std::string& runway
    );

    void saveEvent(
        const std::string& eventType,
        const std::string& targetId,
        const std::string& description
    );

    void setSimulationTime(
        int minutes
    );

    int getSimulationTime(
        int fallbackMinutes
    ) const;

    void resetOperationalState(
        int startMinutes
    );

    void setStandClosed(
        const std::string& standId,
        bool closed
    );

    std::vector<std::string>
    getClosedStands() const;

    void setTaxiwayBlocked(
        const std::string& from,
        const std::string& to,
        bool blocked
    );

    std::vector<std::pair<std::string, std::string>>
    getBlockedTaxiways() const;

    void setFlightDelay(
        const std::string& flightNumber,
        int delayMinutes
    );

    std::optional<int> getFlightDelay(
        const std::string& flightNumber
    ) const;

private:
    void execute(
        const std::string& sql
    );

    sqlite3* database_ = nullptr;
};
