"""Local HTTP adapter for the authoritative C++ operations system.

Simulation snapshots and mutations share one lock. OpenSky is a separate,
transient provider and never writes to the simulation database.
"""
from __future__ import annotations

import argparse
import csv
import json
import mimetypes
import os
from pathlib import Path
import sqlite3
import subprocess
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse

from opensky import get_live_aircraft

ROOT = Path(__file__).resolve().parent
PROJECT = ROOT.parent


class APIError(Exception):
    def __init__(self, status, message, **details):
        super().__init__(message)
        self.status = status
        self.payload = {"ok": False, "error": message, **details}


class Application:
    def __init__(self, database=None, binary=None, live_provider=None):
        self.database = Path(database or os.environ.get("DAL_RAMOS_DB", PROJECT / "dal_ramos.db")).resolve()
        self.binary = Path(binary or os.environ.get("DAL_RAMOS_BINARY", PROJECT / "build" / "esb_ramos")).resolve()
        self.live_provider = live_provider or get_live_aircraft
        self.lock = threading.RLock()
        with (PROJECT / "data/airport/taxi/edges.csv").open(newline="") as stream:
            self.edges = {frozenset((r["from"], r["to"])) for r in csv.DictReader(stream)}
        self.routable_stands = {node[6:] for edge in self.edges for node in edge if node.startswith("STAND_")}

    def invoke(self, *arguments):
        try:
            result = subprocess.run([str(self.binary), *arguments], cwd=PROJECT,
                                    env=dict(os.environ, DAL_RAMOS_DB=str(self.database)),
                                    capture_output=True, text=True, timeout=20, check=True)
            return result.stdout
        except FileNotFoundError as error:
            raise APIError(503, "C++ backend executable unavailable", detail=str(error)) from error
        except subprocess.TimeoutExpired as error:
            raise APIError(504, "C++ backend timed out", detail="Operation exceeded 20 seconds") from error
        except subprocess.CalledProcessError as error:
            raise APIError(500, "C++ operation failed", output=error.stdout, detail=error.stderr) from error
        except OSError as error:
            raise APIError(503, "C++ backend could not start", detail=str(error)) from error

    def initialize(self):
        with self.lock:
            self.database.parent.mkdir(parents=True, exist_ok=True)
            # One fresh plan on startup; saved disruptions, delays and clock survive.
            self.invoke("normal")

    def snapshot(self):
        with self.lock:
            try:
                live = json.loads(self.invoke("live"))
                with sqlite3.connect(self.database, timeout=5) as connection:
                    pending = connection.execute("SELECT dirty FROM plan_state WHERE id=1").fetchone()[0]
                if pending:
                    # Recover an interrupted/failed plan through the same native
                    # optimizer. On failure, return an error, never stale routes.
                    self.invoke("normal")
                    live = json.loads(self.invoke("live"))
                with sqlite3.connect(self.database, timeout=5) as connection:
                    connection.row_factory = sqlite3.Row
                    connection.execute("BEGIN")
                    if connection.execute("SELECT dirty FROM plan_state WHERE id=1").fetchone()[0]:
                        raise APIError(503, "A new optimization plan is pending")
                    def rows(sql, values=()):
                        return [dict(row) for row in connection.execute(sql, values)]
                    runs = rows("SELECT id,runway,total_cost,feasible,estimated_total_distance_m,"
                                "geometry_tie_break_used,created_at FROM optimization_runs ORDER BY id DESC LIMIT 20")
                    for run in runs:
                        run["feasible"] = bool(run["feasible"])
                        run["geometry_tie_break_used"] = bool(run["geometry_tie_break_used"])
                    latest = runs[0] if runs else None
                    run_id = latest["id"] if latest else -1
                    flights = rows("SELECT flight_number,airline,aircraft_type,arrival_min,departure_min,"
                                   "turnaround_min FROM flights WHERE run_id=? ORDER BY arrival_min,flight_number", (run_id,))
                    assignments = rows("SELECT run_id,flight_number,stand_id,cost,route_status,created_at,"
                                       "estimated_round_trip_m,geometry_source,arrival_route_json,departure_route_json,"
                                       "evidence_json FROM assignments WHERE run_id=? ORDER BY flight_number", (run_id,))
                    events = rows("SELECT id,event_type,target_id,description,created_at FROM events ORDER BY id DESC LIMIT 20")
                    event_count = rows("SELECT COUNT(*) AS count FROM events")[0]["count"]
                    blocked = rows("SELECT from_node,to_node FROM blocked_taxiways ORDER BY from_node,to_node")
                for assignment in assignments:
                    for old, new in (("arrival_route_json", "arrival_route"), ("departure_route_json", "departure_route"),
                                     ("evidence_json", "evidence_sources")):
                        assignment[new] = json.loads(assignment.pop(old))
                live_by_flight = {flight["flight"]: flight for flight in live["flights"]}
                for flight in flights:
                    native = live_by_flight.get(flight["flight_number"], {})
                    flight["state"] = native.get("state", "UNKNOWN")
                    flight["delay_minutes"] = native.get("delay_minutes", 0)
                assignments_by_stand = {}
                for assignment in assignments:
                    assignments_by_stand.setdefault(assignment["stand_id"], []).append(assignment)
                for stand in live["stands"]:
                    active = [a["flight_number"] for a in assignments_by_stand.get(stand["stand_id"], [])
                              if live_by_flight.get(a["flight_number"], {}).get("state") != "DEPARTED"]
                    occupied = [number for number in active
                                if live_by_flight.get(number, {}).get("state") in ("PARKED", "READY_FOR_DEPARTURE")]
                    occupied += [r["flight"] for r in stand["initial_occupancy"]
                                 if r["start"] <= live["simulation_minutes"] < r["end"]]
                    stand.update(assigned_flights=active, occupied_by=occupied,
                                 routable=stand["stand_id"] in self.routable_stands,
                                 status="CLOSED" if stand["closed"] else "OCCUPIED" if occupied else
                                        "ASSIGNED" if active else "AVAILABLE")
                status = {"flights": len(flights), "assignments": len(assignments), "events": event_count,
                          "latest_run": latest, "simulation_time": live["simulation_time"],
                          "selected_runway": live["selected_runway"], "parking_positions": len(live["stands"])}
                live["assignments"] = assignments
                live["blocked_taxiways"] = blocked
                return {"status": status, "flights": flights, "assignments": assignments,
                        "events": events, "runs": runs, "live": live, "stands": live["stands"],
                        "blocked_taxiways": blocked}
            except (sqlite3.Error, json.JSONDecodeError, KeyError, TypeError) as error:
                raise APIError(503, "Simulation snapshot unavailable", detail=str(error)) from error

    def operation(self, name, data):
        with self.lock:
            if name == "reset":
                output = self.invoke("reset") + self.invoke("normal")
                return {"ok": True, "changed": True, "output": output}
            if name not in {"close-stand", "open-stand", "delay-flight", "block-taxiway", "unblock-taxiway", "advance"}:
                raise APIError(404, "Unknown operation")
            before = self.snapshot()
            arguments = [name]
            if name in {"close-stand", "open-stand"}:
                stand_id = data.get("stand")
                if not isinstance(stand_id, str) or not stand_id.strip():
                    raise APIError(400, "stand must be a nonempty string")
                stand_id = stand_id.strip()
                stand = next((s for s in before["stands"] if s["stand_id"] == stand_id), None)
                if stand is None:
                    raise APIError(404, "Stand not found")
                if stand["closed"] == (name == "close-stand"):
                    return {"ok": True, "changed": False, "output": "Stand already in requested state."}
                arguments.append(stand_id)
            elif name in {"block-taxiway", "unblock-taxiway"}:
                start, end = data.get("from"), data.get("to")
                if not isinstance(start, str) or not isinstance(end, str) or not start or not end:
                    raise APIError(400, "from and to must be nonempty node strings")
                edge = frozenset((start, end))
                if edge not in self.edges:
                    raise APIError(404, "Taxiway segment not found")
                is_blocked = edge in {frozenset((e["from_node"], e["to_node"])) for e in before["blocked_taxiways"]}
                if is_blocked == (name == "block-taxiway"):
                    return {"ok": True, "changed": False, "output": "Taxiway already in requested state."}
                arguments += [start, end]
            else:
                minutes = data.get("minutes")
                if type(minutes) is not int or not 1 <= minutes < 1440:
                    raise APIError(400, "minutes must be an integer from 1 to 1439")
                if name == "advance":
                    if before["live"]["simulation_minutes"] + minutes >= 1440:
                        raise APIError(400, "Simulation time must remain within the same day")
                else:
                    number = data.get("flight")
                    if not isinstance(number, str) or not number:
                        raise APIError(400, "flight must be a nonempty string")
                    flight = next((f for f in before["live"]["flights"] if f["flight"] == number), None)
                    if flight is None:
                        raise APIError(404, "Flight not found")
                    if flight["departure"] + minutes >= 1440:
                        raise APIError(400, "Flight time must remain within the same day")
                    arguments.append(number)
                arguments.append(str(minutes))
            return {"ok": True, "changed": True, "output": self.invoke(*arguments)}


def make_handler(application):
    class Handler(BaseHTTPRequestHandler):
        def out(self, value, content_type="application/json; charset=utf-8", status=200):
            body = value if isinstance(value, bytes) else json.dumps(value, allow_nan=False).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store" if self.path.startswith("/api/") else "no-cache")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.end_headers()
            try:
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):
                pass

        def do_GET(self):
            try:
                path = urlparse(self.path).path
                if path == "/api/live-aircraft":
                    # Provider status is data: HTTP200 includes explicit AVAILABLE/EMPTY/UNAVAILABLE state.
                    return self.out(application.live_provider())
                names = {"/api/status": "status", "/api/assignments": "assignments", "/api/events": "events",
                         "/api/flights": "flights", "/api/runs": "runs", "/api/live": "live", "/api/stands": "stands"}
                if path == "/api/snapshot" or path in names:
                    snapshot = application.snapshot()
                    return self.out(snapshot if path == "/api/snapshot" else snapshot[names[path]])
                static = {"/": ROOT / "index.html", "/app.js": ROOT / "app.js", "/map.js": ROOT / "map.js",
                          "/style.css": ROOT / "style.css"}
                for filename in ("ltbs_prkg.png", "ltbs_prkg_calibration.json", "taxiway_geometry.json", "chart_registration.json"):
                    static["/assets/" + filename] = ROOT / "assets" / filename
                if path in static and static[path].is_file():
                    content_type = mimetypes.guess_type(static[path])[0] or "application/octet-stream"
                    return self.out(static[path].read_bytes(), content_type)
                raise APIError(404, "Endpoint not found")
            except APIError as error:
                self.out(error.payload, status=error.status)
            except Exception as error:
                self.out({"ok": False, "error": "Request failed", "detail": str(error)}, status=500)

        def do_POST(self):
            try:
                origin = self.headers.get("Origin")
                if origin and urlparse(origin).netloc != self.headers.get("Host"):
                    raise APIError(403, "Cross-origin operation rejected")
                if self.headers.get_content_type() != "application/json":
                    raise APIError(415, "Content-Type must be application/json")
                try:
                    length = int(self.headers.get("Content-Length", "0"))
                except ValueError as error:
                    raise APIError(400, "Invalid Content-Length") from error
                if not 0 <= length <= 65536:
                    raise APIError(413, "Request body too large")
                try:
                    data = json.loads(self.rfile.read(length) or b"{}")
                except (json.JSONDecodeError, UnicodeDecodeError) as error:
                    raise APIError(400, "Invalid JSON") from error
                if not isinstance(data, dict):
                    raise APIError(400, "JSON body must be an object")
                path = urlparse(self.path).path
                prefix = "/api/operations/"
                if not path.startswith(prefix):
                    raise APIError(404, "Endpoint not found")
                self.out(application.operation(path[len(prefix):], data))
            except APIError as error:
                self.out(error.payload, status=error.status)
            except Exception as error:
                self.out({"ok": False, "error": "Operation failed", "detail": str(error)}, status=500)

        def log_message(self, *_args):
            pass
    return Handler


def main():
    parser = argparse.ArgumentParser(description="DAL-RAMOS local dashboard")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--db", type=Path)
    parser.add_argument("--binary", type=Path)
    args = parser.parse_args()
    application = Application(args.db, args.binary)
    try:
        application.initialize()
    except APIError as error:
        print(f"Backend initialization: {error.payload}", flush=True)
    server = ThreadingHTTPServer(("127.0.0.1", args.port), make_handler(application))
    print(f"DAL-RAMOS: http://localhost:{server.server_port}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
