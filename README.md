# DAL-RAMOS

> 🚧 **Geliştirme aşamasında:** Bu proje henüz tamamlanmadı. / **Work in progress:** this project is not finished yet.

A local airport operations and ramp-management prototype for LTBS Dalaman. It combines a C++20 stand optimizer, SQLite operational history, a Python HTTP adapter and a framework-free dashboard over the supplied parking chart.

The package includes a working simulation and an implemented OpenSky live-data adapter. **Real OpenSky access was attempted on 13 September 2026 but timed out in the delivery environment. Receiving and plotting a real aircraft has not been verified.** The exact result is in [the real API report](docs/REAL_API_VERIFICATION.json); offline fixtures are identified separately in [the validation report](docs/VALIDATION_REPORT.md).

## Start the dashboard

The source package needs a C++20 compiler, CMake 3.20+, SQLite development headers/library, and Python 3.10+. Node.js 18+ is needed for the full test suite, not for the running dashboard. Python runtime code uses only the standard library; no npm installation or frontend build is required.

`START_DAL_RAMOS.sh` (Linux/macOS) and `START_DAL_RAMOS.bat` (Windows) invoke the included launcher. With the prerequisites installed, it configures and builds the native program, initializes the database, starts the local server and opens the dashboard. The launcher compiles the application with `BUILD_TESTING=OFF`. Keep its window open while using the dashboard. Linux was tested; Windows/macOS launchers are provided but were not tested on those platforms.

The launcher can also be invoked as:

```bash
python3 scripts/start.py
```

After a manual build, the server can be started independently:

```bash
python3 web/server.py
```

- [Simulation dashboard](http://localhost:8080/)
- [OpenSky live dashboard](http://localhost:8080/?mode=live)

The server binds to `127.0.0.1`. `--port`, `--db` and `--binary` are supported by `web/server.py`. The launcher also supports `--no-browser`, `--build-dir` and `--binary` (use an existing executable without rebuilding). An empty database is created on first startup; previous closures, delays, blocks and simulation time survive restarts. Reset in the dashboard restores the sample scenario.

## Build and verify

For the complete application and test suite:

```bash
cmake -S . -B build -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

CMake registers seven test groups: the three original C++ suites, persistence tests, OpenSky unit tests, actual HTTP integration tests, and frontend tests. C++ assertions remain enabled in Release builds. All tests use isolated databases; OpenSky unit/integration fixtures do not contact the real provider.

```bash
./scripts/validate.sh
```

This script stops on failure and covers configure/build, every CTest group, Python/JavaScript syntax and map JSON. It checks `git diff --check` when Git metadata exists. This source ZIP has no Git history, so that check is explicitly reported as not applicable. Override `DAL_RAMOS_BUILD_DIR` or `DAL_RAMOS_BUILD_CONFIG` when needed. SQLite installations outside normal search paths can be supplied through standard CMake `CMAKE_PREFIX_PATH`.

The HTTP smoke tool defaults to read-only checks against a running server. Its isolated mode starts a real local HTTP server and native backend, exercises every operation and uses an explicitly labelled empty fixture for the external provider:

```bash
python3 scripts/api_smoke_test.py
python3 scripts/api_smoke_test.py --self-host --operations
```

`--operations` against an existing server changes/resets that server's simulation. `--self-host` uses a disposable database.

Real network verification is separate:

```bash
python3 scripts/verify_live_api.py --output real_api_result.json --require-available
```

This makes a real request through `/api/live-aircraft` and writes a credential-free result. `--require-available` fails unless OpenSky actually responds successfully. Without that flag, exit zero only confirms the internal JSON contract, which includes a correctly reported external failure.

## Architecture and persisted state

The sole allocation path is:

`CLI / HTTP → AirportOperationsSystem → GlobalStandOptimizer → StandRoutingEngine → TaxiRouteEngine → TaxiwayGraph`

`GlobalStandOptimizer` checks aircraft compatibility, initial reservations, closures and overlapping flight intervals. Dijkstra chooses paths using the current graph and runway access points. No legacy allocation engine has been restored.

Geometry flows from `geometry_distances.csv` through `TaxiwayGeometryDataLoader` and `TaxiwayGeometryCatalogue` into route candidates, selected assignments, SQLite, JSON and the dashboard. HTTP operations call the same native CLI; Python does not implement a second optimizer.

SQLite saves plans, flight times, assignments, full arrival/departure node paths, route evidence, closures, delays, blocks and clock state. Additive migrations support the supplied older schema. Infeasible optimization runs are recorded with empty assignments, so a previous feasible plan cannot masquerade as the current plan. A persisted pending-plan flag invalidates assignments atomically with disruption changes. If saving the new plan fails, the next snapshot retries native optimization; until it succeeds, the API returns an error and the UI hides old routes and metrics.

HTTP snapshots and operations are serialized within one server process. Use one server per database and avoid simultaneous independent CLI writers. This is a local prototype, not a multi-process dispatch service.

## Operational cost and estimated distance

Operational cost remains the primary optimization objective and uses the existing graph weights. It is **not metres, fuel consumption or elapsed taxi time**.

Estimated physical distance is a separate nullable metric. The secondary tie-break minimizes estimated total round-trip distance only when **every eligible option for every flight has complete geometry**. Otherwise the optimizer uses cost and deterministic stand/flight ordering. Equal cost and distance are resolved deterministically. A selected total is `null` if any selected route lacks an estimate; unknown distance is never reported as zero.

The supplied provisional values are preserved exactly:

| Group | Stand | Estimated one way (m) | Estimated round trip (m) |
|---|---:|---:|---:|
| A1 | 49 | 2332.51 | 4665.02 |
| A1 | 50 | 3267.41 | 6534.81 |
| A1 | 51 | 3262.87 | 6525.75 |
| A1 | 52 | 3276.12 | 6552.23 |
| A1 | 53 | 3279.54 | 6559.08 |
| A1 | 54 | 3300.06 | 6600.13 |
| B1 | 57 | 1706.70 | 3413.41 |
| B1 | 56 | 2354.23 | 4708.47 |
| B1 | 55 | 2383.38 | 4766.77 |

`source=ESTIMATED_FROM_AIP_GEOMETRY`, `validated=false`. Rounded components need not sum to the displayed rounded total. These are estimates from the supplied AIP-derived drawing, not surveyed or official taxiway centreline distances.

Estimates attach only to matching node paths: the B1 branch to stands 55–57, or the A1 branch to stands 49–54, from `RWY_F` and their reverse departures. Other access points/detours have no borrowed distance. The default scenario costs **216 operational units** and estimates **16,243.76 m** in total. Blocking `F_B1 ↔ APRON_B1` selects A1 routes, costs **224**, and estimates **22,381.54 m**. Unblocking restores the original cost and paths.

## Map, routes and 86 parking positions

The 86 identifiers, coordinates, aircraft compatibility and initial reservations come from the existing repository data. The map and searchable stand inventory show AVAILABLE, ASSIGNED, OCCUPIED and CLOSED separately, including assigned flight numbers. States come from the full backend snapshot, not inferred from a limited event log.

Select a flight and switch Arrival/Departure to inspect its actual backend node sequence. The frontend draws only geometry matching that sequence. Arrows follow the tangent of each polyline segment and reverse when the path reverses. Simulated taxi-out begins at departure time; it does not start while the flight is still READY_FOR_DEPARTURE. Map controls support fit, zoom, pan and fullscreen.

`ltbs_prkg_calibration.json`, `taxiway_geometry.json`, the background chart and the nine geometry-distance rows are unchanged from the input project. The original affine calibration reproduces the nine checked stand endpoints with a maximum error of about **0.000614 px**. This does not establish geographic accuracy across the full chart.

That original affine transform extrapolates poorly outside those nine stands. The new `chart_registration.json` therefore adds **estimated display registration** from existing geographic control points and manually read positions on the supplied chart, with piecewise coordinate conversion and an affine fallback. All 86 stand display anchors are included. Chart insets are marked as display insets and excluded from geographic interpolation. Runtime projection and heading conversion are reusable in `web/map.js`. Maintenance regeneration via `scripts/build_chart_registration.py` additionally requires NumPy and SciPy; those packages are not runtime dependencies.

## Simulation and live modes

Simulation uses the sample CSV schedule and SQLite state. The sample starts at 14:20; `data/weather/current.csv` selects runway direction. Advancing the clock updates flight/stand states; delays change actual times and trigger reoptimization. This is a same-day, small-scenario model.

Live uses transient OpenSky state vectors. It never writes observations into the simulation database. Simulation flights, assignments, costs and operation controls are hidden/disabled in live mode. Live stand occupancy is unknown: OpenSky state vectors do not supply stand allocation, commercial schedules or airline delay data.

The live table shows callsign, ICAO24, altitude, speed, heading, contact time and ground/airborne/unknown state. Valid geographic positions are transformed onto the chart; missing coordinates remain unplotted, and off-chart observations remain in the table. Heading uses true track and the local map projection; unknown heading is not replaced with an invented direction. No synthetic live aircraft are generated.

Healthy empty data displays **NO LIVE AIRCRAFT DETECTED**. Network/authentication errors, timeout, stale data and rate limits display an unavailable state. Old aircraft are cleared on failure. Simulation polling uses one coherent `/api/snapshot`, prevents overlapping requests, backs off on errors and recovers automatically. Live polling is separate and respects the provider retry delay.

## OpenSky configuration

The client uses [OpenSky's documented REST API](https://openskynetwork.github.io/opensky-api/rest.html), `GET https://opensky-network.org/api/states/all`, and OAuth2 client credentials at `https://auth.opensky-network.org/auth/realms/opensky-network/protocol/openid-connect/token`. It does not use Basic username/password authentication.

| Environment variable | Default | Meaning |
|---|---|---|
| `OPENSKY_CLIENT_ID` | unset | OAuth2 API client ID |
| `OPENSKY_CLIENT_SECRET` | unset | Matching client secret |
| `OPENSKY_POLL_SECONDS` | `30` | Shared polling interval; 10–3600 seconds |
| `OPENSKY_TIMEOUT_SECONDS` | `8` | Overall request-chain time budget; 1–30 seconds |
| `OPENSKY_RADIUS_KM` | `20` | Bounding-box half-size around the supplied airport reference; 1–200 km |
| `OPENSKY_MAX_AGE_SECONDS` | `120` | Maximum observation age; 10–3600 seconds |
| `DAL_RAMOS_DB` | project `dal_ramos.db` | SQLite database path |
| `DAL_RAMOS_BINARY` | project `build/esb_ramos` | Native executable path; `.exe`/configuration path if applicable |

Set both credentials in the launching process environment, or neither. A single credential or invalid numeric configuration produces an explicit configuration error. Neither credential enables an anonymous real request; successful anonymous access is not guaranteed. No `.env` file is loaded automatically and no secrets or tokens are stored in the source/database.

Tokens are refreshed before expiry and retried once after 401. One locked cache is shared across HTTP threads. Failed requests also enter the cache, with bounded exponential backoff; 429 respects `Retry-After` and OpenSky's `X-Rate-Limit-Retry-After-Seconds`. Larger server-provided delays are preserved. Redirects are refused to avoid forwarding credentials to another URL. Provider responses are size-limited and normalized into named fields with safe null handling.

The default bbox is derived from the existing calibration reference `(36.72, 28.7925)`:
`lamin=36.540338`, `lomin=28.568361`, `lamax=36.899662`, `lomax=29.016639`.

## CLI and HTTP API

Run the CLI from the repository root so its relative data paths resolve:

```bash
./build/esb_ramos normal
./build/esb_ramos live
./build/esb_ramos close-stand 55
./build/esb_ramos open-stand 55
./build/esb_ramos delay-flight PC2222 10
./build/esb_ramos block-taxiway F_B1 APRON_B1
./build/esb_ramos unblock-taxiway APRON_B1 F_B1
./build/esb_ramos advance 10
./build/esb_ramos reset
```

`live` here means a **simulation-state JSON snapshot**. The distinct HTTP `/api/live-aircraft` endpoint supplies OpenSky observations. HTTP names and request bodies are documented in [API.md](docs/API.md).

## Known limits

- Real OpenSky receipt, authenticated access and a real aircraft plotted on the chart remain unverified after the recorded network timeout. A timeout does not prove that credentials were required.
- Full browser interaction was blocked by the delivery environment. Node DOM-output checks and inspected SVG map renders passed; those are not browser screenshots or a real-aircraft demonstration.
- All 86 chart parking positions are represented, but the supplied routable graph and geometry cover stands **49–57**. Alternative/subdivided stand identifiers are inventory positions, not a claim of 86 simultaneously independent stands. Parent/substand geometric exclusion is not modelled.
- The map is a schematic parking chart with insets and estimated registration, not a surveyed radar basemap. Its original nine-point endpoint check is not a global live-position accuracy validation.
- Routing minimizes the supplied weights. It does not model separation, surface conflicts between aircraft, runway queues, pushback clearance or live ATC instructions. Optimization remains suited to the sample-sized schedule.
- Times stay within one day. Long-running databases retain history without automatic pruning. This is a local demonstration tool, not an operational airport control system.
