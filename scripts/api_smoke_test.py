#!/usr/bin/env python3
"""Real HTTP smoke checks. Default: read-only against the running local server.

--self-host uses an isolated SQLite DB and an explicitly labelled EMPTY test
provider, so it is deterministic and never claims external OpenSky access.
Use verify_live_api.py for a real external request.
"""
from __future__ import annotations

import argparse
import contextlib
import json
from pathlib import Path
import sys
import tempfile
import threading
from http.server import ThreadingHTTPServer
from urllib.error import HTTPError
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
BASE = "http://localhost:8080"
GET_ENDPOINTS = ["/api/status", "/api/assignments", "/api/events", "/api/flights", "/api/runs",
                 "/api/live", "/api/live-aircraft", "/api/stands", "/api/snapshot",
                 "/assets/ltbs_prkg_calibration.json", "/assets/taxiway_geometry.json", "/assets/chart_registration.json"]


def request_json(base, path, body=None, *, raw=None, expected=200):
    payload = raw if raw is not None else json.dumps(body).encode() if body is not None else None
    request = Request(base + path, data=payload, headers={"Accept": "application/json", "Content-Type": "application/json"})
    try:
        response = urlopen(request, timeout=35)
    except HTTPError as error:
        response = error
    with response:
        status, value = response.status, json.load(response)
    assert status == expected, (path, status, value)
    return value


def get_json(path):
    return 200, request_json(BASE, path)


def check_live(payload):
    assert isinstance(payload, dict)
    assert {"source", "timestamp", "aircraft", "available", "status", "error", "retry_after_seconds"} <= payload.keys()
    assert payload["source"] == "OPENSKY" and isinstance(payload["aircraft"], list)
    if payload["available"]:
        assert payload["status"] in {"LIVE", "EMPTY"} and payload["error"] is None
    else:
        assert payload["status"] in {"UNAVAILABLE", "RATE_LIMITED"} and payload["error"]
        assert payload["aircraft"] == []
    for aircraft in payload["aircraft"]:
        assert isinstance(aircraft, dict)
        assert {"icao24", "callsign", "latitude", "longitude", "altitude", "velocity", "heading",
                "on_ground", "last_contact", "source", "position_valid"} <= aircraft.keys()
        assert aircraft["source"] == "OPENSKY"


def smoke(base=BASE, operations=False, emit=print):
    for path in GET_ENDPOINTS:
        payload = request_json(base, path)
        if path == "/api/status":
            assert {"flights", "assignments", "events", "latest_run", "parking_positions"} <= payload.keys()
        elif path == "/api/live":
            assert payload["mode"] == "simulation" and "simulation_time" in payload
        elif path == "/api/live-aircraft":
            check_live(payload)
        elif path == "/api/snapshot":
            assert len(payload["stands"]) == payload["status"]["parking_positions"] == 86
        elif path.startswith("/assets/"):
            assert isinstance(payload, dict)
        else:
            assert isinstance(payload, list)
        emit("PASS HTTP GET " + path)
    if not operations:
        return
    def post(operation, body=None, expected=200):
        return request_json(base, "/api/operations/" + operation, body or {}, expected=expected)
    def snap():
        return request_json(base, "/api/snapshot")
    post("reset")
    initial = snap()
    assert initial["status"]["latest_run"]["total_cost"] == 216
    post("close-stand", {"stand": "55"})
    closed = next(s for s in snap()["stands"] if s["stand_id"] == "55")
    assert closed["status"] == "CLOSED"
    assert post("close-stand", {"stand": "55"})["changed"] is False
    post("open-stand", {"stand": "55"})
    assert not next(s for s in snap()["stands"] if s["stand_id"] == "55")["closed"]
    post("delay-flight", {"flight": "PC2222", "minutes": 10})
    delayed = snap()
    for collection, number, arrival in (("flights", "flight_number", "arrival_min"),):
        original = next(f for f in initial[collection] if f[number] == "PC2222")
        current = next(f for f in delayed[collection] if f[number] == "PC2222")
        assert current[arrival] == original[arrival] + 10
    native = next(f for f in delayed["live"]["flights"] if f["flight"] == "PC2222")
    assert native["arrival"] == current["arrival_min"]
    post("advance", {"minutes": 10})
    advanced = snap()
    assert advanced["live"]["simulation_time"] == "14:30"
    assert next(f for f in advanced["flights"] if f["flight_number"] == "TK1234")["state"] == "PARKED"
    assert any("TK1234" in s["occupied_by"] and s["status"] == "OCCUPIED" for s in advanced["stands"])
    post("reset")
    before = snap()
    post("block-taxiway", {"from": "F_B1", "to": "APRON_B1"})
    blocked = snap()
    assert blocked["status"]["latest_run"]["total_cost"] == 224
    assert all("APRON_A1" in a["arrival_route"]["nodes"] for a in blocked["assignments"])
    post("unblock-taxiway", {"from": "APRON_B1", "to": "F_B1"})
    restored = snap()
    assert restored["status"]["latest_run"]["total_cost"] == 216
    assert [a["arrival_route"] for a in before["assignments"]] == [a["arrival_route"] for a in restored["assignments"]]
    assert not restored["blocked_taxiways"]
    post("close-stand", {"stand": "999"}, 404)
    post("delay-flight", {"flight": "UNKNOWN", "minutes": 1}, 404)
    post("block-taxiway", {"from": "NO_NODE", "to": "NO_NODE"}, 404)
    for value in (None, 0, -1, True, 1.5, "1", 2147483647):
        post("advance", {"minutes": value}, 400)
    request_json(base, "/api/operations/reset", raw=b"{", expected=400)
    request_json(base, "/api/operations/reset", raw=b"[]", expected=400)
    request_json(base, "/api/no-such-endpoint", expected=404)
    post("reset")
    emit("PASS all7 operation endpoints, actual path/stand/time changes, input errors and reset")


@contextlib.contextmanager
def isolated_server():
    sys.path.insert(0, str(ROOT / "web"))
    from server import Application, make_handler
    with tempfile.TemporaryDirectory(prefix="dal-api-smoke-") as directory:
        def local_fixture():
            return {"source": "OPENSKY", "mode": "live", "timestamp": 0, "aircraft": [],
                    "available": True, "stale": False, "status": "EMPTY", "error": None,
                    "retry_after_seconds": 30, "poll_seconds": 30, "auth_mode": "anonymous",
                    "test_fixture": "LOCAL HTTP CONTRACT TEST; NOT EXTERNAL API VERIFICATION"}
        application = Application(Path(directory) / "smoke.db", live_provider=local_fixture)
        application.initialize()
        server = ThreadingHTTPServer(("127.0.0.1", 0), make_handler(application))
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}", application
        finally:
            server.shutdown()
            server.server_close()
            worker.join(timeout=5)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--base", default=BASE)
    parser.add_argument("--self-host", action="store_true", help="Isolated DB; clearly labelled offline live-provider fixture")
    parser.add_argument("--operations", action="store_true", help="Also test mutating operations, including reset")
    args = parser.parse_args()
    try:
        if args.self_host:
            print("Isolated HTTP test: local fixture for external data; use verify_live_api.py for real OpenSky verification.")
            with isolated_server() as (base, _application):
                smoke(base, args.operations)
        else:
            smoke(args.base, args.operations)
    except Exception as error:
        print(f"API SMOKE TEST FAILED: {error}", file=sys.stderr)
        return 1
    print("API SMOKE TEST PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
