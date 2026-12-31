"""HTTP integration regressions using isolated C++/SQLite state.

External-provider scenarios use explicitly injected LOCAL UNIT FIXTURES. They
verify the normalized HTTP boundary, not real OpenSky availability.
"""
from concurrent.futures import ThreadPoolExecutor
import io
import json
from pathlib import Path
import sqlite3
import subprocess
import sys
import unittest
from unittest.mock import patch
from urllib.error import HTTPError
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
sys.path.insert(0, str(ROOT / "web"))
from api_smoke_test import isolated_server, request_json, check_live, smoke
from opensky import OpenSkyClient


class Response(io.BytesIO):
    status = 200
    headers = {}


class HTTPIntegrationTests(unittest.TestCase):
    def setUp(self):
        self.context = isolated_server()
        self.base, self.app = self.context.__enter__()
        self.addCleanup(self.context.__exit__, None, None, None)

    def get(self, path="/api/snapshot", expected=200):
        return request_json(self.base, path, expected=expected)

    def post(self, name, body=None, expected=200):
        return request_json(self.base, "/api/operations/" + name, body or {}, expected=expected)

    def test_all_read_and_operation_endpoints(self):
        smoke(self.base, operations=True, emit=lambda _message: None)

    def test_normalized_live_empty_error_and_malformed_http_contract(self):
        # These states are LOCAL UNIT FIXTURES and never enter the simulation DB.
        before = self.get()
        state = ["abc123", " FIXTURE ", "TEST", 2000, 2000, 28.793, 36.725,
                 500, False, 100, 270, 0, None, 505, None, False, 0]
        for raw, expected_status in (({"time": 2000, "states": [state]}, "LIVE"),
                                     ({"time": 2000, "states": None}, "EMPTY"),
                                     ({"time": 2000, "states": "invalid"}, "UNAVAILABLE"),
                                     ({"time": 2000, "states": [[None]]}, "UNAVAILABLE")):
            def transport(_request, timeout, payload=raw):
                self.assertGreater(timeout, 0)
                return Response(json.dumps(payload).encode())
            client = OpenSkyClient(opener=transport, monotonic=lambda: 0, wall_time=lambda: 2000)
            self.app.live_provider = client.get_live_aircraft
            payload = self.get("/api/live-aircraft")
            check_live(payload)
            self.assertEqual(payload["status"], expected_status)
            if payload["aircraft"]:
                self.assertEqual(payload["aircraft"][0]["callsign"], "FIXTURE")
                self.assertIsInstance(payload["aircraft"][0], dict)
        self.assertEqual(self.get()["assignments"], before["assignments"])
        self.assertEqual(self.get()["flights"], before["flights"])

    def test_live_rate_limit_and_timeout_remain_http200_with_explicit_failure(self):
        for error, code in ((HTTPError("https://opensky-network.org/api/states/all", 429, "limit", {"Retry-After": "90"}, io.BytesIO()), "RATE_LIMITED"),
                            (TimeoutError(), "TIMEOUT")):
            calls = []
            def transport(request, timeout):
                calls.append(request.full_url)
                raise error
            client = OpenSkyClient(opener=transport, monotonic=lambda: 0, wall_time=lambda: 2000)
            self.app.live_provider = client.get_live_aircraft
            first, second = self.get("/api/live-aircraft"), self.get("/api/live-aircraft")
            self.assertFalse(first["available"])
            self.assertEqual(first["error"]["code"], code)
            self.assertEqual(first, second)
            self.assertEqual(len(calls), 1)
            if code == "RATE_LIMITED":
                self.assertGreaterEqual(first["retry_after_seconds"], 90)

    def test_missing_backend_recovers_and_does_not_break_live(self):
        binary = self.app.binary
        self.app.binary = ROOT / "build" / "NO_SUCH_EXECUTABLE"
        response = self.get(expected=503)
        self.assertIn("unavailable", response["error"])
        check_live(self.get("/api/live-aircraft"))
        self.app.binary = binary
        self.assertEqual(self.get()["status"]["flights"], 4)

    def test_subprocess_stderr_timeout_and_json_errors_are_reported(self):
        failure = subprocess.CalledProcessError(2, ["test-only"], output="LOCAL TEST partial output", stderr="LOCAL TEST backend stderr")
        with patch("server.subprocess.run", side_effect=failure):
            error = self.get(expected=500)
            self.assertEqual(error["output"], failure.stdout)
            self.assertEqual(error["detail"], failure.stderr)
        with patch("server.subprocess.run", side_effect=subprocess.TimeoutExpired(["test-only"], 20)):
            self.assertIn("timed out", self.get(expected=504)["error"])
        with patch.object(self.app, "invoke", return_value="{not-json"):
            self.assertIn("snapshot", self.get(expected=503)["error"])
        self.assertEqual(self.get()["status"]["flights"], 4)

    def test_failed_plan_save_never_serves_old_assignments_and_recovers(self):
        cases = (("close-stand", {"stand": "56"}),
                 ("delay-flight", {"flight": "PC2222", "minutes": 10}),
                 ("block-taxiway", {"from": "F_B1", "to": "APRON_B1"}))
        for name, body in cases:
            with self.subTest(operation=name):
                self.post("reset")
                before = self.get()
                if name == "close-stand":
                    self.assertTrue(any(a["stand_id"] == body["stand"] for a in before["assignments"]))
                # A real SQLite failure after the state mutation, inside native
                # plan persistence. No mocked native subprocess is involved.
                with sqlite3.connect(self.app.database) as connection:
                    connection.execute("CREATE TRIGGER test_plan_failure BEFORE INSERT ON optimization_runs "
                                       "BEGIN SELECT RAISE(ABORT, 'LOCAL TEST plan storage failure'); END")
                failure = self.post(name, body, expected=500)
                self.assertIn("plan storage failure", failure["detail"])
                unavailable = self.get(expected=500)
                self.assertNotIn("assignments", unavailable)
                with sqlite3.connect(self.app.database) as connection:
                    self.assertEqual(connection.execute("SELECT dirty FROM plan_state").fetchone()[0], 1)
                    connection.execute("DROP TRIGGER test_plan_failure")
                recovered = self.get()
                self.assertTrue(recovered["status"]["latest_run"]["feasible"])
                self.assertGreater(recovered["status"]["latest_run"]["id"], before["status"]["latest_run"]["id"])
                if name == "close-stand":
                    self.assertTrue(all(a["stand_id"] != body["stand"] for a in recovered["assignments"]))
                elif name == "delay-flight":
                    flight = next(f for f in recovered["flights"] if f["flight_number"] == "PC2222")
                    self.assertEqual(flight["delay_minutes"], 10)
                    self.assertEqual(flight["arrival_min"], next(f["arrival_min"] for f in before["flights"]
                                                              if f["flight_number"] == "PC2222") + 10)
                else:
                    self.assertEqual(recovered["status"]["latest_run"]["total_cost"], 224)
                    self.assertTrue(all("APRON_B1" not in a["arrival_route"]["nodes"] for a in recovered["assignments"]))
                with sqlite3.connect(self.app.database) as connection:
                    self.assertEqual(connection.execute("SELECT dirty FROM plan_state").fetchone()[0], 0)

    def test_closed_state_survives_event_history_limit_and_infeasible_plan(self):
        self.post("close-stand", {"stand": "55"})
        for _ in range(21):
            self.post("delay-flight", {"flight": "PC2222", "minutes": 1})
        snapshot = self.get()
        self.assertEqual(len(snapshot["events"]), 20)
        self.assertEqual(snapshot["status"]["events"], 22)
        self.assertFalse(any(e["event_type"] == "STAND_CLOSED" for e in snapshot["events"]))
        self.assertEqual(next(s for s in snapshot["stands"] if s["stand_id"] == "55")["status"], "CLOSED")
        for stand in range(49, 58):
            self.post("close-stand", {"stand": str(stand)})
        snapshot = self.get()
        self.assertFalse(snapshot["status"]["latest_run"]["feasible"])
        self.assertEqual(snapshot["assignments"], [])
        self.assertEqual(snapshot["status"]["assignments"], 0)
        self.assertEqual(snapshot["status"]["flights"], 4)
        self.post("open-stand", {"stand": "57"})
        self.assertFalse(self.get()["status"]["latest_run"]["feasible"])
        for stand in (55, 56):
            self.post("open-stand", {"stand": str(stand)})
        self.assertTrue(self.get()["status"]["latest_run"]["feasible"])

    def test_concurrent_operations_are_serialized(self):
        before = self.get()["live"]["simulation_minutes"]
        with ThreadPoolExecutor(max_workers=4) as pool:
            results = list(pool.map(lambda _index: self.post("advance", {"minutes": 1}), range(6)))
        self.assertTrue(all(result["ok"] for result in results))
        after = self.get()
        self.assertEqual(after["live"]["simulation_minutes"], before + 6)
        self.assertEqual(len(after["assignments"]), after["status"]["assignments"])

    def test_request_content_type_and_origin_errors_are_json(self):
        for headers, expected in (({"Content-Type": "text/plain"}, 415),
                                  ({"Content-Type": "application/json", "Origin": "https://unrelated.invalid"}, 403)):
            request = Request(self.base + "/api/operations/reset", data=b"{}", headers=headers)
            with self.assertRaises(HTTPError) as raised:
                urlopen(request, timeout=5)
            with raised.exception as error:
                self.assertEqual(error.code, expected)
                self.assertIsInstance(json.load(error)["error"], str)


if __name__ == "__main__":
    unittest.main()
