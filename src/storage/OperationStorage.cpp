#include "storage/OperationStorage.hpp"

#include "simulation/FlightScenario.hpp"
#include "simulation/GlobalStandOptimizer.hpp"
#include "models/Aircraft.hpp"
#include "models/Flight.hpp"
#include "utils/Json.hpp"

#include <sqlite3.h>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>

namespace
{
class Statement
{
public:
    Statement(sqlite3* database, const std::string& sql) : database_(database)
    {
        sqlite3_stmt* raw = nullptr;
        const int status = sqlite3_prepare_v2(database_, sql.c_str(), -1, &raw, nullptr);
        statement_.reset(raw);
        if (status != SQLITE_OK) fail();
    }
    void bind(int index, const std::string& value)
    {
        check(sqlite3_bind_text(statement_.get(), index, value.c_str(), -1, SQLITE_TRANSIENT));
    }
    void bind(int index, sqlite3_int64 value)
    {
        check(sqlite3_bind_int64(statement_.get(), index, value));
    }
    void bind(int index, int value) { bind(index, static_cast<sqlite3_int64>(value)); }
    void bind(int index, double value) { check(sqlite3_bind_double(statement_.get(), index, value)); }
    void bind(int index, const std::optional<double>& value)
    {
        if (value) bind(index, *value);
        else check(sqlite3_bind_null(statement_.get(), index));
    }
    bool row()
    {
        const int result = sqlite3_step(statement_.get());
        if (result == SQLITE_ROW) return true;
        if (result == SQLITE_DONE) return false;
        fail();
    }
    void execute()
    {
        if (sqlite3_step(statement_.get()) != SQLITE_DONE) fail();
    }
    std::string text(int column) const
    {
        const auto* value = sqlite3_column_text(statement_.get(), column);
        return value ? reinterpret_cast<const char*>(value) : "";
    }
    int integer(int column) const { return sqlite3_column_int(statement_.get(), column); }
private:
    void check(int result) { if (result != SQLITE_OK) fail(); }
    [[noreturn]] void fail() const { throw std::runtime_error(sqlite3_errmsg(database_)); }
    sqlite3* database_;
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement_{nullptr, sqlite3_finalize};
};
}

OperationStorage::OperationStorage(const std::string& filename)
{
    if (sqlite3_open(filename.c_str(), &database_) != SQLITE_OK)
    {
        const std::string message = database_ ? sqlite3_errmsg(database_) : "Allocation failed";
        sqlite3_close(database_);
        database_ = nullptr;
        throw std::runtime_error("Could not open SQLite database: " + message);
    }
    sqlite3_busy_timeout(database_, 5000);
}

OperationStorage::~OperationStorage()
{
    if (database_) sqlite3_close(database_);
}

void OperationStorage::execute(const std::string& sql)
{
    char* rawError = nullptr;
    const int result = sqlite3_exec(database_, sql.c_str(), nullptr, nullptr, &rawError);
    std::unique_ptr<char, decltype(&sqlite3_free)> error(rawError, sqlite3_free);
    if (result != SQLITE_OK)
        throw std::runtime_error(error ? error.get() : sqlite3_errmsg(database_));
}

void OperationStorage::initialize()
{
    execute("CREATE TABLE IF NOT EXISTS flights (id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "flight_number TEXT NOT NULL,airline TEXT NOT NULL,registration TEXT NOT NULL,"
            "aircraft_type TEXT NOT NULL,arrival_min INTEGER NOT NULL,departure_min INTEGER NOT NULL,"
            "turnaround_min INTEGER NOT NULL,run_id INTEGER);");
    execute("CREATE TABLE IF NOT EXISTS simulation_state (id INTEGER PRIMARY KEY CHECK(id=1),"
            "current_minutes INTEGER NOT NULL);");
    execute("CREATE TABLE IF NOT EXISTS closed_stands (stand_id TEXT PRIMARY KEY,"
            "closed_at TEXT DEFAULT CURRENT_TIMESTAMP);");
    execute("CREATE TABLE IF NOT EXISTS blocked_taxiways (from_node TEXT NOT NULL,to_node TEXT NOT NULL,"
            "blocked_at TEXT DEFAULT CURRENT_TIMESTAMP,PRIMARY KEY(from_node,to_node));");
    execute("CREATE TABLE IF NOT EXISTS flight_delays (flight_number TEXT PRIMARY KEY,delay_minutes INTEGER NOT NULL);");
    execute("CREATE TABLE IF NOT EXISTS optimization_runs (id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "runway TEXT NOT NULL,total_cost REAL NOT NULL,created_at TEXT DEFAULT CURRENT_TIMESTAMP);");
    execute("CREATE TABLE IF NOT EXISTS events (id INTEGER PRIMARY KEY AUTOINCREMENT,event_type TEXT NOT NULL,"
            "target_id TEXT NOT NULL,description TEXT NOT NULL,created_at TEXT DEFAULT CURRENT_TIMESTAMP);");
    execute("CREATE TABLE IF NOT EXISTS assignments (id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "flight_number TEXT NOT NULL,stand_id TEXT NOT NULL,cost REAL NOT NULL,route_status TEXT NOT NULL,"
            "run_id INTEGER,created_at TEXT DEFAULT CURRENT_TIMESTAMP);");

    // Additive migration keeps databases from previous versions usable.
    const auto addColumn = [&](const std::string& table, const std::string& name, const std::string& definition)
    {
        bool exists = false;
        {
            Statement columns(database_, "PRAGMA table_info(" + table + ");");
            while (columns.row()) exists = exists || columns.text(1) == name;
        }
        if (!exists) execute("ALTER TABLE " + table + " ADD COLUMN " + name + " " + definition + ";");
    };
    addColumn("optimization_runs", "feasible", "INTEGER NOT NULL DEFAULT 1");
    addColumn("optimization_runs", "estimated_total_distance_m", "REAL");
    addColumn("optimization_runs", "geometry_tie_break_used", "INTEGER NOT NULL DEFAULT 0");
    addColumn("assignments", "estimated_round_trip_m", "REAL");
    addColumn("assignments", "geometry_source", "TEXT NOT NULL DEFAULT ''");
    addColumn("assignments", "arrival_route_json", "TEXT NOT NULL DEFAULT '{}'");
    addColumn("assignments", "departure_route_json", "TEXT NOT NULL DEFAULT '{}'");
    addColumn("assignments", "evidence_json", "TEXT NOT NULL DEFAULT '[]'");
    execute("CREATE INDEX IF NOT EXISTS flights_run_idx ON flights(run_id);");
    execute("CREATE INDEX IF NOT EXISTS assignments_run_idx ON assignments(run_id);");
    execute("CREATE TABLE IF NOT EXISTS plan_state (id INTEGER PRIMARY KEY CHECK(id=1),"
            "dirty INTEGER NOT NULL DEFAULT 0);");
    execute("INSERT OR IGNORE INTO plan_state(id,dirty) VALUES(1,0);");
    // A mutation and its invalidation commit together, even if the process dies
    // before optimization. Only a fully committed new plan can clear this flag.
    for (const std::string table : {"closed_stands", "blocked_taxiways", "flight_delays"})
        for (const std::string action : {"INSERT", "UPDATE", "DELETE"})
            execute("CREATE TRIGGER IF NOT EXISTS plan_dirty_" + table + "_" + action +
                    " AFTER " + action + " ON " + table +
                    " BEGIN UPDATE plan_state SET dirty=1 WHERE id=1; END;");
}

void OperationStorage::saveOptimization(const FlightScenario& scenario,
    const GlobalOptimizationResult& result, const std::string& runway)
{
    execute("BEGIN IMMEDIATE;");
    try
    {
        // Persist infeasible runs too: a failed plan must invalidate old assignments.
        Statement run(database_, "INSERT INTO optimization_runs(runway,total_cost,feasible,estimated_total_distance_m,geometry_tie_break_used)"
                                 " VALUES(?,?,?,?,?);");
        run.bind(1, runway);
        run.bind(2, result.totalCost);
        run.bind(3, static_cast<int>(result.found));
        run.bind(4, result.estimatedTotalDistanceMeters);
        run.bind(5, static_cast<int>(result.geometryTieBreakUsed));
        run.execute();
        const auto runId = sqlite3_last_insert_rowid(database_);
        for (const Flight* flight : scenario.getFlights())
        {
            Statement record(database_, "INSERT INTO flights(run_id,flight_number,airline,registration,aircraft_type,"
                                        "arrival_min,departure_min,turnaround_min) VALUES(?,?,?,?,?,?,?,?);");
            record.bind(1, runId);
            record.bind(2, flight->getFlightNumber());
            record.bind(3, flight->getAirline());
            record.bind(4, flight->getAircraft().getRegistration());
            record.bind(5, flight->getAircraft().getType().getTypeCode());
            record.bind(6, flight->getArrival().toMinutes());
            record.bind(7, flight->getDeparture().toMinutes());
            record.bind(8, flight->getDeparture().toMinutes() - flight->getArrival().toMinutes());
            record.execute();
        }
        for (const auto& entry : result.schedule)
        {
            if (!entry.assigned) continue;
            Statement record(database_, "INSERT INTO assignments(run_id,flight_number,stand_id,cost,route_status,"
                                        "estimated_round_trip_m,geometry_source,arrival_route_json,departure_route_json,"
                                        "evidence_json) VALUES(?,?,?,?,?,?,?,?,?,?);");
            record.bind(1, runId);
            record.bind(2, entry.flightNumber);
            record.bind(3, entry.standId);
            record.bind(4, entry.cost);
            record.bind(5, std::string(entry.routeValidated ? "VALIDATED" : "PROVISIONAL"));
            record.bind(6, entry.estimatedRoundTripMeters);
            record.bind(7, entry.geometrySource);
            record.bind(8, Json::route(entry.arrivalRoute));
            record.bind(9, Json::route(entry.departureRoute));
            record.bind(10, Json::strings(entry.evidenceSources));
            record.execute();
        }
        execute("UPDATE plan_state SET dirty=0 WHERE id=1;");
        execute("COMMIT;");
    }
    catch (...)
    {
        execute("ROLLBACK;");
        throw;
    }
}

void OperationStorage::saveEvent(const std::string& type, const std::string& target, const std::string& description)
{
    Statement statement(database_, "INSERT INTO events(event_type,target_id,description) VALUES(?,?,?);");
    statement.bind(1, type); statement.bind(2, target); statement.bind(3, description);
    statement.execute();
}

void OperationStorage::setStandClosed(const std::string& standId, bool closed)
{
    Statement statement(database_, closed ? "INSERT OR IGNORE INTO closed_stands(stand_id) VALUES(?);"
                                         : "DELETE FROM closed_stands WHERE stand_id=?;");
    statement.bind(1, standId);
    statement.execute();
}

std::vector<std::string> OperationStorage::getClosedStands() const
{
    Statement statement(database_, "SELECT stand_id FROM closed_stands ORDER BY stand_id;");
    std::vector<std::string> result;
    while (statement.row()) result.push_back(statement.text(0));
    return result;
}

void OperationStorage::setTaxiwayBlocked(const std::string& from, const std::string& to, bool blocked)
{
    // Undirected disruptions use one canonical key, including reverse-order reopen.
    const auto [first, second] = std::minmax(from, to);
    Statement erase(database_, "DELETE FROM blocked_taxiways WHERE (from_node=? AND to_node=?)"
                              " OR (from_node=? AND to_node=?);");
    erase.bind(1, first); erase.bind(2, second); erase.bind(3, second); erase.bind(4, first);
    erase.execute();
    if (blocked)
    {
        Statement insert(database_, "INSERT INTO blocked_taxiways(from_node,to_node) VALUES(?,?);");
        insert.bind(1, first); insert.bind(2, second); insert.execute();
    }
}

std::vector<std::pair<std::string, std::string>> OperationStorage::getBlockedTaxiways() const
{
    Statement statement(database_, "SELECT from_node,to_node FROM blocked_taxiways ORDER BY from_node,to_node;");
    std::vector<std::pair<std::string, std::string>> result;
    while (statement.row()) result.emplace_back(statement.text(0), statement.text(1));
    return result;
}

void OperationStorage::setFlightDelay(const std::string& flightNumber, int minutes)
{
    Statement statement(database_, minutes <= 0 ? "DELETE FROM flight_delays WHERE flight_number=?;"
        : "INSERT INTO flight_delays(flight_number,delay_minutes) VALUES(?,?)"
          " ON CONFLICT(flight_number) DO UPDATE SET delay_minutes=excluded.delay_minutes;");
    statement.bind(1, flightNumber);
    if (minutes > 0) statement.bind(2, minutes);
    statement.execute();
}

std::optional<int> OperationStorage::getFlightDelay(const std::string& flightNumber) const
{
    Statement statement(database_, "SELECT delay_minutes FROM flight_delays WHERE flight_number=?;");
    statement.bind(1, flightNumber);
    if (statement.row()) return statement.integer(0);
    return std::nullopt;
}

void OperationStorage::setSimulationTime(int minutes)
{
    Statement statement(database_, "INSERT INTO simulation_state(id,current_minutes) VALUES(1,?)"
                                   " ON CONFLICT(id) DO UPDATE SET current_minutes=excluded.current_minutes;");
    statement.bind(1, minutes); statement.execute();
}

int OperationStorage::getSimulationTime(int fallbackMinutes) const
{
    Statement statement(database_, "SELECT current_minutes FROM simulation_state WHERE id=1;");
    return statement.row() ? statement.integer(0) : fallbackMinutes;
}

void OperationStorage::resetOperationalState(int startMinutes)
{
    execute("BEGIN IMMEDIATE;");
    try
    {
        for (const std::string table : {"assignments", "flights", "optimization_runs", "events", "closed_stands",
                                       "blocked_taxiways", "flight_delays", "simulation_state"})
            execute("DELETE FROM " + table + ";");
        setSimulationTime(startMinutes);
        execute("DELETE FROM sqlite_sequence WHERE name IN ('assignments','flights','optimization_runs','events');");
        execute("COMMIT;");
    }
    catch (...)
    {
        execute("ROLLBACK;");
        throw;
    }
}
