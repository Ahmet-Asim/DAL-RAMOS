# Final validation report

Delivery date: 13 September 2026. Source authority: uploaded DAL-RAMOS_PROJECT archive. The handoff was used as historical guidance. The source archive contains no Git metadata; no commit history or clean Git status is claimed.

## Result

The completed source builds cleanly and all seven CTest groups pass. The final validation uses a fresh Release build directory, compiling the complete native backend and all three original C++ test binaries. No pre-existing executable was used to establish the final result. The application launcher also served a real native simulation snapshot and the root dashboard HTML over local HTTP.

OpenSky integration is implemented but external live success is **not verified**. The real attempt timed out. No real aircraft was observed, and no test fixture is represented as a real observation.

## Changes completed

- Corrected the three stale `stand55` references in DataLoaderTests TEST 6 to `stand55Geometry`; TEST 7 retains its own `stand55` variable.
- Preserved the sole authoritative optimizer architecture, all supplied stand data and geometry provenance.
- Propagated estimated physical distance and full route/evidence fields through candidates, optimization, persistence, CLI, HTTP and UI.
- Added a deterministic distance tie-break only for complete geometry coverage, subordinate to operational cost.
- Fixed delayed flight times, restored state, reversed taxiway reopening, infeasible-plan persistence and invalid-operation handling.
- Added transactional plan invalidation and recovery after a failure while saving an updated plan. The regression deliberately closes an assigned stand, delays a flight and blocks B1, then injects a real SQLite save failure. No stale assignments are served; removing the fault permits automatic recovery.
- Connected the dashboard to coherent backend snapshots, all 86 stand states, actual selected routes, tangent-aligned arrows, error/backoff states and separate live data.
- Implemented real OpenSky OAuth2 client credentials, token expiry, one retry after 401, response normalization, null handling, request deadline, caching, 429/backoff and safe empty/unavailable results.
- Added portable source launch helpers, complete build/runtime configuration, API documentation and integrated validation.

## Final test evidence

| Group | Coverage | Result |
|---|---|---|
| `esb_core_tests` | Original core regressions, Dijkstra, wind/runway selection, compatibility, provisional routes, geometry propagation and deterministic optimization | PASS |
| `esb_simulation_system_test` | Simulation states, advance, restored times and invalid-delay atomicity | PASS |
| `esb_data_loader_tests` | Original loaders/catalogues, strict geometry-v2 input, malformed values, duplicates and preserved estimates | PASS |
| `esb_persistence_tests` | 5 isolated actual C++/SQLite process tests | 5/5 PASS |
| `esb_opensky_tests` | 31 offline transport/normalization tests, including shared-client concurrency | 31/31 PASS |
| `esb_http_api_tests` | 9 actual local HTTP integration tests, including all existing reads and all seven operations, provider fixtures, failures and recovery | 9/9 PASS |
| `esb_frontend_tests` | 13 map/data tests and 8 DOM-output tests | 21/21 PASS |

That is **45 Python tests, 21 JavaScript tests, and the 3 original C++ regression binaries**, grouped as 7/7 passing CTest entries. These are different counting levels, not 69 individually enumerated C++/Python/JS cases. The final full CTest run took 7.45 seconds. After strengthening the assigned-stand fault-injection case, the affected HTTP group was rerun and passed again.

`./scripts/validate.sh` passed configure/build, all CTest groups, Python syntax, both frontend JavaScript syntax checks and all map JSON checks. Git diff checking was explicitly not applicable because the archive has no Git metadata. Changed source files were also checked for trailing whitespace.

Verified environment: Linux, GCC 13.3.0, CMake 4.4.3, SQLite 3.45.1, Python 3.12.14, Node.js 24.19.0. Required build dependencies were supplied in the execution environment; machine-specific toolchain files and paths are not included in the deliverable.

## Operation and route evidence

Fresh sample run with wind 180 degrees at 12 kt selects RWY 19 / access `RWY_F`:

| Scenario | Operational cost | Estimated total round trip | Selected stands |
|---|---:|---:|---|
| Normal | 216 | 16,243.76 m | PC2222/PC4444:57; TK1234/TK3333:56 |
| Block `F_B1 ↔ APRON_B1` | 224 | 22,381.54 m | PC2222/PC4444:51; TK1234/TK3333:49 |
| Reopen using reverse endpoint order | 216 | 16,243.76 m | Original stands and paths restored |

Normal arrivals use `RWY_F → F_B1 → APRON_B1 → STAND_56/57`. Blocked arrivals use `RWY_F → F_B1 → F_A1 → APRON_A1 → STAND_49/51`. Departures reverse those actual node sequences. Unknown access/detour geometry is left unavailable rather than reusing another route's estimate or drawing a substitute line.

The HTTP suite checks reset, close/open, delay, block/unblock, advance, invalid values, unknown IDs, repeated idempotent operations, six concurrent advance requests, the 20-event history limit, full infeasibility and recovery. Clock advance to 14:30 marks TK1234 parked and its stand occupied. Input errors do not silently change valid state.

## Real API verification — restricted result

The included [machine-readable record](REAL_API_VERIFICATION.json) was produced by `scripts/verify_live_api.py`, using a real OpenSky client behind an actual local `/api/live-aircraft` HTTP handler.

- Attempt time: `2026-09-13T17:46:00.280987+00:00`.
- External endpoint: `https://opensky-network.org/api/states/all` with the documented Dalaman bounding box.
- Authentication mode: anonymous; OAuth2 credentials were not supplied.
- A real network GET was attempted; transport returned a timeout before any external HTTP response was received.
- Internal HTTP result: 200, normalized `status=UNAVAILABLE`, `available=false`, `error.code=TIMEOUT`, `aircraft=[]`, retry 30 seconds.
- `external_access_verified=false`, `real_aircraft_observed=0`.
- This is not proof of a credential gate, authentication success, successful provider data receipt or real aircraft rendering.

OAuth2 form encoding, token expiry, 401 retry, 429 headers, stale/empty/malformed/null data, cache deadlines and recovery were verified with explicitly labelled local unit fixtures. The HTTP frontend calls the production endpoint; its live rendering was exercised with labelled fixtures only. API implementation and real-data acceptance are reported separately.

## Frontend and map evidence

The actual native snapshot was fed through the production frontend in a Node VM DOM harness. Tests cover 86 markers, selected paths, arrival/departure controls, provisional metrics, stand states, no-feasible-plan handling, failure/recovery, live empty data, unavailable/rate-limit messages, coordinate clipping, null headings and independent simulation/live display.

The actual SVG map overlay generated from the native TK1234→56 snapshot was composed over the original chart and rendered with Inkscape. Arrival and departure renders, including a 700-pixel fit view, were inspected: 86 stand markers, 13 route arrows, direction reversal, in-chart labels and no map overflow. Full-chart stand labels are dense; zoom and the searchable inventory are available.

These renders are **not browser screenshots**. Attempts to open the local dashboard using the available browser returned `net::ERR_BLOCKED_BY_CLIENT` for localhost and 127.0.0.1. Actual browser layout, pointer interaction and real live-aircraft plotting therefore remain unverified. Temporary render files are excluded from the source package.

Original calibration still matches the nine supplied endpoints within 0.000615 px (observed maximum approximately 0.00061425 px). Supplemental full-chart display registration remains estimated and unvalidated. Neither check establishes surveyed map or live-coordinate accuracy.

## Remaining limitations

See the README for details: incomplete external OpenSky verification; no full-browser QA; only stands 49–57 connected in the supplied taxi graph; estimated schematic chart/inset registration; no parent/substand exclusion, aircraft separation or taxiway traffic scheduling; same-day, sample-sized optimization; no automatic history pruning; and one HTTP process per database with independent concurrent CLI writers unsupported.

## Exact source changes

The following lists compare deliverable source against the uploaded project. Runtime databases, build products and caches are intentionally excluded.

### Modified files

- `.gitignore`
- `CMakeLists.txt`
- `README.md`
- `include/graph/StandRoutingEngine.hpp`
- `include/graph/TaxiRoute.hpp`
- `include/simulation/AirportOperationsSystem.hpp`
- `include/simulation/FlightScheduleEntry.hpp`
- `include/simulation/GlobalStandOptimizer.hpp`
- `include/storage/OperationStorage.hpp`
- `scripts/api_smoke_test.py`
- `scripts/validate.sh`
- `src/cli/Cli.cpp`
- `src/data/TaxiwayGeometryDataLoader.cpp`
- `src/graph/StandRoutingEngine.cpp`
- `src/models/Flight.cpp`
- `src/simulation/AirportOperationsSystem.cpp`
- `src/simulation/GlobalStandOptimizer.cpp`
- `src/simulation/SimulationClock.cpp`
- `src/storage/OperationStorage.cpp`
- `tests/CoreTests.cpp`
- `tests/DataLoaderTests.cpp`
- `tests/SimulationSystemTest.cpp`
- `web/app.js`
- `web/index.html`
- `web/opensky.py`
- `web/server.py`
- `web/style.css`

### Added files

- `START_DAL_RAMOS.bat`
- `START_DAL_RAMOS.sh`
- `docs/API.md`
- `docs/REAL_API_VERIFICATION.json`
- `docs/VALIDATION_REPORT.md`
- `include/utils/Json.hpp`
- `scripts/build_chart_registration.py`
- `scripts/start.py`
- `scripts/verify_live_api.py`
- `tests/frontend_dom_tests.js`
- `tests/map_tests.js`
- `tests/test_http_api.py`
- `tests/test_opensky.py`
- `tests/test_persistence.py`
- `web/assets/chart_registration.json`
- `web/map.js`

### Preserved source assets

| File | SHA-256; byte-identical to uploaded project |
|---|---|
| `data/airport/stands.csv` | `a47ff0c9ef43380e3871823610b05e9d2cc916111f556117e0630463f2c0713f` |
| `data/airport/taxi/geometry_distances.csv` | `27dbe4d805b8e85c24dbee1e7c3f3939f2f6a4f8abf24fa67d51ccdc5a8c8f16` |
| `web/assets/ltbs_prkg_calibration.json` | `da7eca65338819eb7f09ba12e68e7e10124660e40e78e347c25f4eb2ab04d933` |
| `web/assets/taxiway_geometry.json` | `4681649447f412751a5ee27567a1e6a4ef28e517ead10165ccb0f9da814e0221` |
| `web/assets/ltbs_prkg.png` | `76b4c574e23760a78a7836f537b65f735f6b66ec85d7d6d498bddf1ef156e05f` |

## Package

`DAL-RAMOS_FINAL.zip` contains the complete source at archive root: CMake, README, launchers, src, include, data, tests, web, scripts and docs. It excludes Git metadata, build outputs, runtime databases, caches, temporary diagnostics and credentials. The archive is a source deliverable; prerequisites listed in README are still needed on the destination computer.
