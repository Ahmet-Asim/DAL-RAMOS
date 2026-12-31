# HTTP API

All API responses are JSON. Simulation reads use the authoritative native backend and the latest persisted plan. The browser uses `/api/snapshot` to avoid combining separate responses from different operation revisions.

## Reads

| Method/path | Shape and purpose |
|---|---|
| GET `/api/status` | Object: `flights`, `assignments`, `events`, `latest_run`, `simulation_time`, `selected_runway`, `parking_positions` |
| GET `/api/assignments` | Latest-plan assignment array with operational cost, estimated distance, arrival/departure routes and evidence |
| GET `/api/events` | Newest 20 event objects; full count is in status |
| GET `/api/flights` | Latest-plan flight array, actual arrival/departure minutes, state and delay |
| GET `/api/runs` | Newest 20 optimization runs, including feasibility and separate metrics |
| GET `/api/live` | Simulation clock, flight states, complete stands, assignments and blocked taxiways; `mode=simulation` |
| GET `/api/stands` | 86 native stand records, source coordinates, compatibility, reservations and current states |
| GET `/api/snapshot` | One object containing `status`, `flights`, `assignments`, `events`, `runs`, `live`, `stands`, `blocked_taxiways` |
| GET `/api/live-aircraft` | Separate transient OpenSky response; never updates the simulation database |

Each route has `found`, `validated`, `operational_cost`, `estimated_physical_distance_m`, `geometry_source`, `geometry_validated`, `nodes` and `evidence_sources`. Estimated distance is nullable. Current geometry source is `ESTIMATED_FROM_AIP_GEOMETRY`, with geometry validation false.

Assignments include `flight_number`, `stand_id`, `cost`, `route_status`, `estimated_round_trip_m`, `geometry_source`, `arrival_route`, `departure_route`, and `evidence_sources`. Runs add `feasible`, `estimated_total_distance_m` and `geometry_tie_break_used`. An infeasible latest run has no assignments; its numeric stored cost is not a successful plan cost and the dashboard shows a dash.

Stand records distinguish `closed`, `assigned_flights`, `occupied_by`, `initial_occupancy`, `routable` and `status`. States use CLOSED first, then OCCUPIED, ASSIGNED or AVAILABLE. Historical assignments for departed flights do not occupy a stand. Routable means the supplied graph contains a stand node; it does not guarantee aircraft compatibility or availability.

## Operations

POST with `Content-Type: application/json`:

| Path | JSON body |
|---|---|
| `/api/operations/reset` | `{}` |
| `/api/operations/close-stand` | `{"stand":"55"}` |
| `/api/operations/open-stand` | `{"stand":"55"}` |
| `/api/operations/delay-flight` | `{"flight":"PC2222","minutes":10}` |
| `/api/operations/block-taxiway` | `{"from":"F_B1","to":"APRON_B1"}` |
| `/api/operations/unblock-taxiway` | `{"from":"APRON_B1","to":"F_B1"}` |
| `/api/operations/advance` | `{"minutes":10}` |

Success returns HTTP 200 with `ok`, `changed` and native `output`. Closing an already closed stand, opening an open stand and repeating a block/unblock are successful with `changed=false`. Undirected block keys work in either endpoint order. Operations optimize through C++, and reset creates the normal sample plan.

Minutes must be integer 1–1439, excluding booleans, and must not carry flight/simulation time into the next day. Unknown IDs/segments are rejected. Errors return `ok=false`, `error`, and useful `detail`/native `output` when available.

| HTTP status | Meaning |
|---|---|
| 400 | Invalid JSON, body shape, values or time range |
| 403 | Cross-origin operation request |
| 404 | Unknown endpoint, flight, stand or taxiway segment |
| 413 | Request body exceeds 64 KiB |
| 415 | Missing/incorrect JSON content type |
| 500 | Native operation failure; stderr is included in `detail` |
| 503 | Missing backend, invalid native snapshot or pending plan |
| 504 | Native subprocess exceeded its 20-second timeout |

If a disruption commits but plan storage fails, persisted invalidation prevents old assignments from being returned. Snapshot reads retry native planning. A continuing planning failure returns an error; once the underlying fault is removed, the next snapshot recovers without discarding the requested disruption.

## OpenSky normalized contract

HTTP 200 indicates that the internal endpoint returned a valid envelope. Inspect `available`, `status` and `error` to determine provider health. It does **not** by itself prove successful external access.

Envelope fields:

- `source="OPENSKY"`, `mode="live"`, `auth_mode` (`anonymous`, `oauth2` or `configuration_error`).
- `status`: LIVE, EMPTY, UNAVAILABLE or RATE_LIMITED; `available` and `stale` booleans.
- `timestamp`: external response Unix time or null; `fetched_at` and `last_success_at` are local Unix times or null.
- `aircraft`: normalized array; `error`: null or `{code,message,http_status?}`.
- `bbox`, `poll_seconds`, `retry_after_seconds`, `dropped_states`.

Each aircraft has `icao24`, trimmed nullable `callsign`, `origin_country`, `latitude`, `longitude`, `position_valid`, `time_position`, `last_contact`, `altitude`, `baro_altitude`, `geo_altitude`, `velocity`, `heading`, `vertical_rate`, `on_ground`, `squawk`, `position_source`, `source` and `status`.

Altitude is in metres, velocity and vertical rate in metres/second, heading in degrees of true track, and times in Unix seconds. The UI labels unit conversions explicitly. Null coordinates/headings remain unknown. Invalid/expired/out-of-bbox observations are filtered; malformed vectors are not replaced with generated aircraft. Valid records with no position remain available for the table without a map marker.

`states=null` or an empty array is a healthy EMPTY response. Completely malformed data produces UNAVAILABLE/MALFORMED_DATA. Timeout, network/authentication failure and 429 produce explicit error codes and no aircraft. Cached observations age out and failure clears previously displayed aircraft. The real recorded delivery response is in [REAL_API_VERIFICATION.json](REAL_API_VERIFICATION.json).
