cmake_minimum_required(VERSION 3.20)

project(ESB_RAMOS VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SQLite3 REQUIRED)

add_library(esb_ramos_core STATIC
    src/models/AircraftType.cpp
    src/models/Aircraft.cpp
    src/models/Stand.cpp
    src/models/TimePoint.cpp
    src/models/Flight.cpp
    src/models/Apron.cpp
    src/models/Runway.cpp

    src/allocation/CompatibilityEngine.cpp
    src/allocation/StandCatalogue.cpp
    src/allocation/StandOccupancy.cpp
    src/allocation/CandidateStandEngine.cpp
    src/simulation/FlightScenario.cpp
    src/simulation/GlobalStandOptimizer.cpp
    src/simulation/DisruptionEngine.cpp
    src/simulation/SimulationClock.cpp
    src/simulation/FlightStateResolver.cpp
    src/storage/OperationStorage.cpp
    src/simulation/AirportOperationsSystem.cpp

    src/data/DalamanStandData.cpp
    src/data/CoordinateParser.cpp
    src/data/AircraftTypeCatalog.cpp
    src/data/FlightDataLoader.cpp
    src/data/OccupancyDataLoader.cpp
    src/data/DalamanTaxiwayData.cpp
    src/data/TaxiwayGeometryDataLoader.cpp
    src/data/TaxiwayGeometryCatalogue.cpp
    src/data/TaxiwayDataLoader.cpp
    src/data/TaxiwayNodeDataLoader.cpp
    src/data/RunwayAccessDataLoader.cpp
    src/data/WindDataLoader.cpp

    src/graph/TaxiwayGraph.cpp

    src/utils/GeoDistance.cpp
    src/utils/StandGeometry.cpp
    src/weather/Wind.cpp
    src/weather/RunwayDirectionSelector.cpp
    src/weather/RunwayAccessResolver.cpp
    src/graph/TaxiRouteEngine.cpp
    src/graph/StandRoutingEngine.cpp
)
target_include_directories(esb_ramos_core PUBLIC ${PROJECT_SOURCE_DIR}/include)
if(TARGET SQLite3::SQLite3)
    target_link_libraries(esb_ramos_core PUBLIC SQLite3::SQLite3)
else()
    target_link_libraries(esb_ramos_core PUBLIC SQLite::SQLite3)
endif()

add_executable(esb_ramos src/main.cpp src/cli/Cli.cpp)
target_link_libraries(esb_ramos PRIVATE esb_ramos_core)

include(CTest)

function(add_ramos_test target source)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE esb_ramos_core)
    # These regression suites use assert; keep the checks active in Release too.
    if(MSVC)
        target_compile_options(${target} PRIVATE /UNDEBUG)
    else()
        target_compile_options(${target} PRIVATE -UNDEBUG)
    endif()
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    )
endfunction()

if(BUILD_TESTING)
    find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
    find_program(DAL_RAMOS_NODE_EXECUTABLE NAMES node nodejs REQUIRED)

    add_ramos_test(esb_core_tests tests/CoreTests.cpp)
    add_ramos_test(esb_simulation_system_test tests/SimulationSystemTest.cpp)
    add_ramos_test(esb_data_loader_tests tests/DataLoaderTests.cpp)

    foreach(suite IN ITEMS persistence opensky http_api)
        add_test(NAME esb_${suite}_tests
            COMMAND ${Python3_EXECUTABLE} -m unittest discover
                    -s tests -p test_${suite}.py -v)
        set_tests_properties(esb_${suite}_tests PROPERTIES
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
            ENVIRONMENT "DAL_RAMOS_BINARY=$<TARGET_FILE:esb_ramos>"
            TIMEOUT 120)
    endforeach()
    add_test(NAME esb_frontend_tests
        COMMAND ${DAL_RAMOS_NODE_EXECUTABLE} --test
                tests/map_tests.js tests/frontend_dom_tests.js)
    set_tests_properties(esb_frontend_tests PROPERTIES
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        ENVIRONMENT "DAL_RAMOS_BINARY=$<TARGET_FILE:esb_ramos>;PYTHON=${Python3_EXECUTABLE}"
        TIMEOUT 60)
endif()
