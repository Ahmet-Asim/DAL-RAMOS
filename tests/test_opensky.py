"""Offline OpenSky unit tests using synthetic states, credentials and transport.

No test calls OpenSky or loads real OAuth credentials. HTTP behavior is exercised
through the public client interface with fake clocks and urllib-like responses.
"""
from collections import deque
from concurrent.futures import ThreadPoolExecutor
from email.message import Message
from email.utils import formatdate
import io
import json
import math
from pathlib import Path
import socket
import sys
import threading
import unittest
from unittest import mock
from urllib.error import HTTPError, URLError
from urllib.parse import parse_qs, urlparse

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "web"))
import opensky

TOKEN_URL = "https://auth.opensky-network.org/auth/realms/opensky-network/protocol/openid-connect/token"
STATES_URL = "https://opensky-network.org/api/states/all"
FAKE_CLIENT_ID = "offline-unit-client"
FAKE_CLIENT_SECRET = "fake-secret-for-offline-unit-tests"


class FakeClock:
    def __init__(self):
        self.monotonic_seconds = 1000.0
        self.wall_seconds = 1700000000.0

    def monotonic(self):
        return self.monotonic_seconds

    def wall_time(self):
        return self.wall_seconds

    def advance(self, seconds):
        self.monotonic_seconds += seconds
        self.wall_seconds += seconds


class FakeResponse:
    def __init__(self, payload, status=200, headers=None):
        if isinstance(payload, bytes):
            body = payload
        else:
            body = json.dumps(payload).encode("utf-8")
        self.body = io.BytesIO(body)
        self.status = status
        self.headers = Message()
        for name, value in (headers or {}).items():
            self.headers[name] = str(value)

    def read(self, size=-1):
        return self.body.read(size)

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.body.close()
        return False


class FakeTransport:
    def __init__(self, *outcomes):
        self.outcomes = deque(outcomes)
        self.requests = []
        self.lock = threading.Lock()

    def __call__(self, request, timeout):
        with self.lock:
            self.requests.append((request, timeout))
            if not self.outcomes:
                raise AssertionError("Unexpected external fetch in offline unit test")
            outcome = self.outcomes.popleft()
        if isinstance(outcome, BaseException):
            raise outcome
        if callable(outcome):
            return outcome(request, timeout)
        if isinstance(outcome, FakeResponse):
            return outcome
        return FakeResponse(outcome)


def http_error(code, headers=None, message="Synthetic unit test HTTP failure"):
    response_headers = Message()
    for name, value in (headers or {}).items():
        response_headers[name] = str(value)
    return HTTPError(STATES_URL, code, message, response_headers, io.BytesIO(b""))


def state_row(timestamp=1700000000, icao24="abcdef", **changes):
    # Positions 0..16 follow OpenSky's state-vector response format. Coordinates
    # are synthetic points near the existing CAL reference, not observed traffic.
    row = [icao24, " TEST123 ", "Unit Test", timestamp - 1, timestamp,
           28.7925, 36.72, 1000.0, False, 100.0, 90.0, 0.0,
           None, 1100.0, "1234", False, 0]
    indexes = {"callsign": 1, "time_position": 3, "last_contact": 4,
               "longitude": 5, "latitude": 6, "baro_altitude": 7,
               "on_ground": 8, "velocity": 9, "heading": 10,
               "vertical_rate": 11, "geo_altitude": 13}
    for name, value in changes.items():
        row[indexes[name]] = value
    return row


def states_payload(clock, states=None):
    timestamp = int(clock.wall_time())
    if states is None:
        states = [state_row(timestamp)]
    return {"time": timestamp, "states": states}


class OpenSkyNormalizationTests(unittest.TestCase):
    def test_bbox_uses_existing_calibration_reference_and_requested_radius(self):
        calibration = json.loads((ROOT / "web/assets/ltbs_prkg_calibration.json").read_text())
        reference = calibration["reference"]
        small = opensky.bbox_from_calibration(10.0)
        large = opensky.bbox_from_calibration(20.0)
        self.assertEqual(set(large), {"lamin", "lomin", "lamax", "lomax"})
        self.assertAlmostEqual((large["lamin"] + large["lamax"]) / 2,
                               reference["latitude"], places=6)
        self.assertAlmostEqual((large["lomin"] + large["lomax"]) / 2,
                               reference["longitude"], places=6)
        north_south_radius = (large["lamax"] - large["lamin"]) / 2 * 111.2
        east_west_radius = (large["lomax"] - large["lomin"]) / 2 * 111.2 * math.cos(math.radians(reference["latitude"]))
        self.assertAlmostEqual(north_south_radius, 20.0, delta=0.25)
        self.assertAlmostEqual(east_west_radius, 20.0, delta=0.25)
        self.assertAlmostEqual(large["lamax"] - large["lamin"],
                               2 * (small["lamax"] - small["lamin"]), places=6)

    def test_null_and_empty_states_are_healthy_empty_payloads(self):
        for states in (None, []):
            with self.subTest(states=states):
                result = opensky.normalize_payload({"time": 1700000000, "states": states})
                self.assertEqual(result["timestamp"], 1700000000)
                self.assertEqual(result["aircraft"], [])
                self.assertEqual(result["dropped_states"], 0)
        self.assertEqual(opensky.normalize_payload({"time": 0, "states": []})["timestamp"], 0)

    def test_malformed_structure_and_timestamp_are_rejected(self):
        payloads = [None, [], "invalid", {}, {"time": 1700000000},
                    {"time": 1700000000, "states": {}},
                    {"time": 1700000000, "states": "invalid"}]
        payloads.extend({"time": value, "states": []}
                        for value in (None, True, -1, 0.5, "1700000000", float("nan"), float("inf")))
        for payload in payloads:
            with self.subTest(payload=payload), self.assertRaises(ValueError):
                opensky.normalize_payload(payload)

    def test_all_malformed_state_vectors_raise_instead_of_reporting_no_aircraft(self):
        for rows in ([[1]], ["not a vector"], [{}], [state_row(icao24="nothex")],
                     [state_row(icao24="abcd")], [state_row(icao24=None)]):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                opensky.normalize_payload({"time": 1700000000, "states": rows})

    def test_valid_vectors_and_extra_fields_are_normalized(self):
        row = state_row() + ["extra future API field"]
        result = opensky.normalize_payload({"time": 1700000000, "states": [row]})
        self.assertEqual(result["dropped_states"], 0)
        aircraft = result["aircraft"][0]
        self.assertEqual(aircraft["source"], "OPENSKY")
        self.assertEqual(aircraft["icao24"], "abcdef")
        self.assertEqual(aircraft["callsign"], "TEST123")
        self.assertEqual(aircraft["latitude"], 36.72)
        self.assertEqual(aircraft["longitude"], 28.7925)
        self.assertEqual(aircraft["baro_altitude"], 1000.0)
        self.assertEqual(aircraft["geo_altitude"], 1100.0)
        self.assertIsInstance(aircraft["altitude"], (int, float))
        self.assertEqual(aircraft["velocity"], 100.0)
        self.assertEqual(aircraft["heading"], 90.0)
        self.assertEqual(aircraft["last_contact"], 1700000000)
        self.assertEqual(aircraft["time_position"], 1699999999)
        self.assertIs(aircraft["on_ground"], False)
        self.assertEqual(aircraft["status"], "AIRBORNE")
        self.assertTrue(aircraft["position_valid"])

    def test_invalid_and_missing_numbers_are_null_without_invented_coordinates(self):
        row = state_row(latitude=100, longitude=float("nan"),
                        baro_altitude="not-a-number", geo_altitude=float("inf"),
                        velocity=None, heading=True, time_position=None,
                        last_contact=None, on_ground="false", callsign=None)
        result = opensky.normalize_payload({"time": 1700000000, "states": [row]})
        aircraft = result["aircraft"][0]
        for field in ("latitude", "longitude", "altitude", "baro_altitude", "geo_altitude",
                      "velocity", "heading", "time_position", "last_contact", "on_ground", "callsign"):
            self.assertIsNone(aircraft[field], field)
        self.assertFalse(aircraft["position_valid"])
        self.assertEqual(aircraft["status"], "UNKNOWN")

    def test_boolean_ground_status_and_zero_measurements_are_preserved(self):
        for ground, expected in ((True, "GROUND"), (False, "AIRBORNE"), (None, "UNKNOWN"), (1, "UNKNOWN")):
            with self.subTest(ground=ground):
                row = state_row(on_ground=ground, velocity=0, heading=0, baro_altitude=0, geo_altitude=0)
                aircraft = opensky.normalize_payload({"time": 1700000000, "states": [row]})["aircraft"][0]
                self.assertEqual(aircraft["status"], expected)
                self.assertEqual(aircraft["velocity"], 0)
                self.assertEqual(aircraft["heading"], 0)
                self.assertEqual(aircraft["altitude"], 0)
                if ground is not True and ground is not False:
                    self.assertIsNone(aircraft["on_ground"])

    def test_malformed_rows_drop_but_valid_rows_survive(self):
        result = opensky.normalize_payload({"time": 1700000000, "states": [[1], None, state_row()]})
        self.assertEqual(len(result["aircraft"]), 1)
        self.assertEqual(result["dropped_states"], 2)

    def test_old_contacts_drop_and_age_boundary_is_inclusive(self):
        rows = [state_row(icao24="000001", last_contact=1699999879),
                state_row(icao24="000002", last_contact=1699999880)]
        result = opensky.normalize_payload({"time": 1700000000, "states": rows}, max_age_seconds=120)
        self.assertEqual([a["icao24"] for a in result["aircraft"]], ["000002"])
        self.assertEqual(result["dropped_states"], 1)
        empty = opensky.normalize_payload({"time": 1700000000, "states": rows[:1]}, max_age_seconds=120)
        self.assertEqual(empty["aircraft"], [])
        self.assertEqual(empty["dropped_states"], 1)

    def test_bbox_drops_outside_positions_and_retains_unknown_positions(self):
        bbox = opensky.bbox_from_calibration(20.0)
        rows = [state_row(icao24="000001"),
                state_row(icao24="000002", latitude=0, longitude=0),
                state_row(icao24="000003", latitude=None, longitude=None)]
        result = opensky.normalize_payload({"time": 1700000000, "states": rows}, bbox=bbox)
        self.assertEqual({a["icao24"] for a in result["aircraft"]}, {"000001", "000003"})
        self.assertEqual(result["dropped_states"], 1)
        unknown = next(a for a in result["aircraft"] if a["icao24"] == "000003")
        self.assertFalse(unknown["position_valid"])
        self.assertIsNone(unknown["latitude"])
        self.assertIsNone(unknown["longitude"])

    def test_duplicate_icao_keeps_latest_contact_independent_of_input_order(self):
        old = state_row(last_contact=1699999990, callsign="OLD")
        latest = state_row(last_contact=1700000000, callsign="LATEST")
        for rows in ([old, latest], [latest, old]):
            result = opensky.normalize_payload({"time": 1700000000, "states": rows})
            self.assertEqual(len(result["aircraft"]), 1)
            self.assertEqual(result["aircraft"][0]["callsign"], "LATEST")
            self.assertEqual(result["aircraft"][0]["last_contact"], 1700000000)


class OpenSkyClientTests(unittest.TestCase):
    def setUp(self):
        self.clock = FakeClock()

    def client(self, transport, authenticated=False, **settings):
        config = opensky.OpenSkyConfig(
            client_id=FAKE_CLIENT_ID if authenticated else "",
            client_secret=FAKE_CLIENT_SECRET if authenticated else "",
            **settings)
        return opensky.OpenSkyClient(config=config, opener=transport,
                                    monotonic=self.clock.monotonic, wall_time=self.clock.wall_time)

    def assert_envelope(self, result):
        required = {"source", "mode", "timestamp", "aircraft", "available", "stale", "status",
                    "auth_mode", "error", "retry_after_seconds", "bbox", "poll_seconds",
                    "last_success_at", "fetched_at", "dropped_states"}
        self.assertTrue(required.issubset(result.keys()), required - result.keys())
        self.assertEqual(result["source"], "OPENSKY")
        self.assertEqual(result["mode"], "live")
        self.assertIsInstance(result["aircraft"], list)
        self.assertIsInstance(result["available"], bool)
        self.assertIsInstance(result["stale"], bool)

    def test_anonymous_request_uses_primary_endpoint_bbox_and_timeout(self):
        transport = FakeTransport(states_payload(self.clock))
        client = self.client(transport, timeout_seconds=4.0, radius_km=20.0)
        result = client.get_live_aircraft()
        self.assert_envelope(result)
        self.assertEqual(result["auth_mode"], "anonymous")
        self.assertEqual(result["status"], "LIVE")
        self.assertTrue(result["available"])
        self.assertFalse(result["stale"])
        self.assertIsNone(result["error"])
        self.assertEqual(len(transport.requests), 1)
        request, timeout = transport.requests[0]
        self.assertEqual(request.get_method(), "GET")
        parsed = urlparse(request.full_url)
        self.assertEqual(parsed.scheme + "://" + parsed.netloc + parsed.path, STATES_URL)
        self.assertIsNone(request.get_header("Authorization"))
        query = parse_qs(parsed.query)
        for name, value in result["bbox"].items():
            self.assertAlmostEqual(float(query[name][0]), value, places=6)
        self.assertEqual(timeout, 4.0)
        self.assertEqual(result["bbox"], opensky.bbox_from_calibration(20.0))

    def test_healthy_empty_response_differs_from_unavailable(self):
        for states in (None, []):
            with self.subTest(states=states):
                transport = FakeTransport({"time": int(self.clock.wall_time()), "states": states})
                result = self.client(transport).get_live_aircraft()
                self.assert_envelope(result)
                self.assertEqual(result["status"], "EMPTY")
                self.assertTrue(result["available"])
                self.assertFalse(result["stale"])
                self.assertEqual(result["aircraft"], [])
                self.assertIsNone(result["error"])
                self.assertIsNotNone(result["last_success_at"])

    def test_oauth_uses_client_credentials_form_then_bearer_token(self):
        transport = FakeTransport({"access_token": "unit-token-A", "expires_in": 3600}, states_payload(self.clock))
        result = self.client(transport, authenticated=True).get_live_aircraft()
        self.assert_envelope(result)
        self.assertEqual(result["status"], "LIVE")
        self.assertEqual(result["auth_mode"], "oauth2")
        self.assertEqual(len(transport.requests), 2)
        token_request = transport.requests[0][0]
        self.assertEqual(token_request.full_url, TOKEN_URL)
        self.assertEqual(token_request.get_method(), "POST")
        fields = parse_qs(token_request.data.decode("utf-8"))
        self.assertEqual(fields, {"grant_type": ["client_credentials"],
                                  "client_id": [FAKE_CLIENT_ID], "client_secret": [FAKE_CLIENT_SECRET]})
        self.assertIn("application/x-www-form-urlencoded", token_request.get_header("Content-type"))
        self.assertEqual(transport.requests[1][0].get_header("Authorization"), "Bearer unit-token-A")
        self.assertNotIn(FAKE_CLIENT_SECRET, json.dumps(result))
        self.assertNotIn("unit-token-A", json.dumps(result))

    def test_success_poll_cache_avoids_duplicate_requests(self):
        transport = FakeTransport(states_payload(self.clock), lambda request, timeout: FakeResponse(states_payload(self.clock)))
        client = self.client(transport, poll_seconds=30.0)
        first = client.get_live_aircraft()
        self.clock.advance(29.0)
        cached = client.get_live_aircraft()
        self.assertEqual(len(transport.requests), 1)
        self.assertEqual(cached["timestamp"], first["timestamp"])
        self.clock.advance(2.0)
        refreshed = client.get_live_aircraft()
        self.assertEqual(len(transport.requests), 2)
        self.assertGreater(refreshed["timestamp"], first["timestamp"])
        self.assertEqual(refreshed["poll_seconds"], 30.0)

    def test_cached_observations_age_out_before_the_next_external_poll(self):
        transport = FakeTransport(states_payload(self.clock))
        client = self.client(transport, poll_seconds=300.0, max_age_seconds=120.0)
        self.assertEqual(client.get_live_aircraft()["status"], "LIVE")
        self.clock.advance(121.0)
        result = client.get_live_aircraft()
        self.assertEqual(result["status"], "EMPTY")
        self.assertTrue(result["available"])
        self.assertEqual(result["aircraft"], [])
        self.assertEqual(len(transport.requests), 1)

    def test_token_refreshes_proactively_near_expiry(self):
        transport = FakeTransport(
            {"access_token": "unit-token-A", "expires_in": 100}, states_payload(self.clock),
            {"access_token": "unit-token-B", "expires_in": 3600},
            lambda request, timeout: FakeResponse(states_payload(self.clock)))
        client = self.client(transport, authenticated=True, poll_seconds=30.0)
        self.assertEqual(client.get_live_aircraft()["status"], "LIVE")
        self.clock.advance(99.0)
        self.assertEqual(client.get_live_aircraft()["status"], "LIVE")
        self.assertEqual(len(transport.requests), 4)
        self.assertEqual(transport.requests[2][0].full_url, TOKEN_URL)
        self.assertEqual(transport.requests[3][0].get_header("Authorization"), "Bearer unit-token-B")

    def test_unexpired_token_reuses_authentication_on_next_poll(self):
        transport = FakeTransport({"access_token": "unit-token-A", "expires_in": 3600},
                                  states_payload(self.clock),
                                  lambda request, timeout: FakeResponse(states_payload(self.clock)))
        client = self.client(transport, authenticated=True)
        client.get_live_aircraft()
        self.clock.advance(31.0)
        self.assertEqual(client.get_live_aircraft()["status"], "LIVE")
        self.assertEqual(len(transport.requests), 3)
        self.assertEqual(transport.requests[2][0].get_header("Authorization"), "Bearer unit-token-A")

    def test_401_refreshes_token_once_and_retries_original_states_request(self):
        transport = FakeTransport({"access_token": "unit-token-A", "expires_in": 3600}, http_error(401),
                                  {"access_token": "unit-token-B", "expires_in": 3600}, states_payload(self.clock))
        result = self.client(transport, authenticated=True).get_live_aircraft()
        self.assertEqual(result["status"], "LIVE")
        self.assertEqual(len(transport.requests), 4)
        self.assertEqual(transport.requests[0][0].full_url, TOKEN_URL)
        self.assertEqual(transport.requests[2][0].full_url, TOKEN_URL)
        self.assertEqual(transport.requests[1][0].full_url, transport.requests[3][0].full_url)
        self.assertEqual(transport.requests[3][0].get_header("Authorization"), "Bearer unit-token-B")

    def test_repeated_401_stops_after_one_retry_and_caches_failure(self):
        transport = FakeTransport({"access_token": "unit-token-A", "expires_in": 3600}, http_error(401),
                                  {"access_token": "unit-token-B", "expires_in": 3600}, http_error(401))
        client = self.client(transport, authenticated=True)
        result = client.get_live_aircraft()
        self.assertEqual(result["status"], "UNAVAILABLE")
        self.assertEqual(result["error"]["code"], "AUTHENTICATION_FAILED")
        self.assertEqual(result["aircraft"], [])
        self.assertFalse(result["available"])
        self.assertEqual(len(transport.requests), 4)
        self.assertEqual(client.get_live_aircraft()["status"], "UNAVAILABLE")
        self.assertEqual(len(transport.requests), 4)

    def test_anonymous_401_is_explicit_and_does_not_attempt_oauth(self):
        transport = FakeTransport(http_error(401))
        result = self.client(transport).get_live_aircraft()
        self.assertEqual(result["status"], "UNAVAILABLE")
        self.assertEqual(result["error"]["code"], "AUTHENTICATION_REQUIRED")
        self.assertEqual(len(transport.requests), 1)

    def test_partial_credentials_fail_closed_without_external_request(self):
        for client_id, client_secret in ((FAKE_CLIENT_ID, ""), ("", FAKE_CLIENT_SECRET)):
            with self.subTest(client_id=client_id):
                transport = FakeTransport()
                config = opensky.OpenSkyConfig(client_id=client_id, client_secret=client_secret)
                client = opensky.OpenSkyClient(config, opener=transport,
                                              monotonic=self.clock.monotonic, wall_time=self.clock.wall_time)
                result = client.get_live_aircraft()
                self.assert_envelope(result)
                self.assertEqual(result["auth_mode"], "configuration_error")
                self.assertEqual(result["status"], "UNAVAILABLE")
                self.assertEqual(result["error"]["code"], "CONFIGURATION_ERROR")
                self.assertFalse(result["available"])
                self.assertEqual(result["aircraft"], [])
                self.assertEqual(transport.requests, [])

    def test_invalid_numeric_configuration_prevents_external_requests(self):
        for settings in ({"poll_seconds": 0}, {"poll_seconds": float("nan")},
                         {"timeout_seconds": float("inf")}, {"timeout_seconds": 31},
                         {"radius_km": 0}, {"radius_km": 201},
                         {"max_age_seconds": 0}, {"max_age_seconds": True}):
            with self.subTest(settings=settings):
                transport = FakeTransport()
                result = self.client(transport, **settings).get_live_aircraft()
                self.assertEqual(result["status"], "UNAVAILABLE")
                self.assertEqual(result["auth_mode"], "configuration_error")
                self.assertEqual(result["error"]["code"], "CONFIGURATION_ERROR")
                self.assertEqual(transport.requests, [])

    def test_failure_clears_previously_visible_aircraft_and_is_cached(self):
        transport = FakeTransport(states_payload(self.clock), URLError("Synthetic offline failure"))
        client = self.client(transport)
        successful = client.get_live_aircraft()
        self.assertEqual(len(successful["aircraft"]), 1)
        self.clock.advance(31.0)
        failed = client.get_live_aircraft()
        self.assert_envelope(failed)
        self.assertEqual(failed["status"], "UNAVAILABLE")
        self.assertFalse(failed["available"])
        self.assertTrue(failed["stale"])
        self.assertEqual(failed["aircraft"], [])
        self.assertEqual(failed["last_success_at"], successful["last_success_at"])
        self.assertEqual(failed["error"]["code"], "NETWORK_ERROR")
        self.clock.advance(1.0)
        self.assertEqual(client.get_live_aircraft()["aircraft"], [])
        self.assertEqual(len(transport.requests), 2)

    def test_network_and_timeout_errors_are_sanitized(self):
        leaked_text = FAKE_CLIENT_SECRET + " unit-token-A"
        for error, code in ((URLError(leaked_text), "NETWORK_ERROR"),
                            (URLError(TimeoutError(leaked_text)), "TIMEOUT"),
                            (TimeoutError(leaked_text), "TIMEOUT"),
                            (socket.timeout(leaked_text), "TIMEOUT")):
            with self.subTest(code=code):
                transport = FakeTransport({"access_token": "unit-token-A", "expires_in": 3600}, error)
                result = self.client(transport, authenticated=True).get_live_aircraft()
                self.assertEqual(result["error"]["code"], code)
                self.assertEqual(result["status"], "UNAVAILABLE")
                self.assertEqual(result["aircraft"], [])
                self.assertNotIn(FAKE_CLIENT_SECRET, json.dumps(result))
                self.assertNotIn("unit-token-A", json.dumps(result))

    def test_malformed_api_and_token_data_report_unavailable(self):
        for payload in (b"not-json", {"time": 1700000000, "states": [[1]]}, {"states": []}):
            with self.subTest(payload=payload):
                result = self.client(FakeTransport(payload)).get_live_aircraft()
                self.assertEqual(result["status"], "UNAVAILABLE")
                self.assertFalse(result["available"])
                self.assertEqual(result["aircraft"], [])
                self.assertEqual(result["error"]["code"], "MALFORMED_DATA")
        for token in ({"expires_in": 3600}, {"access_token": "unit-token-A", "expires_in": -1}):
            with self.subTest(token=token):
                transport = FakeTransport(token)
                result = self.client(transport, authenticated=True).get_live_aircraft()
                self.assertEqual(result["status"], "UNAVAILABLE")
                self.assertFalse(result["available"])
                self.assertEqual(result["aircraft"], [])
                self.assertEqual(len(transport.requests), 1)

    def test_429_retry_headers_suppress_polls_until_retry_window(self):
        for headers in ({"Retry-After": "90"}, {"X-Rate-Limit-Retry-After-Seconds": "90"}):
            with self.subTest(headers=headers):
                self.clock = FakeClock()
                transport = FakeTransport(http_error(429, headers),
                                          lambda request, timeout: FakeResponse(states_payload(self.clock)))
                client = self.client(transport)
                result = client.get_live_aircraft()
                self.assert_envelope(result)
                self.assertEqual(result["status"], "RATE_LIMITED")
                self.assertEqual(result["error"]["code"], "RATE_LIMITED")
                self.assertEqual(result["aircraft"], [])
                self.assertFalse(result["available"])
                self.assertGreaterEqual(result["retry_after_seconds"], 90)
                self.clock.advance(89.0)
                self.assertEqual(client.get_live_aircraft()["status"], "RATE_LIMITED")
                self.assertEqual(len(transport.requests), 1)
                self.clock.advance(2.0)
                self.assertEqual(client.get_live_aircraft()["status"], "LIVE")
                self.assertEqual(len(transport.requests), 2)

    def test_429_http_date_header_is_respected(self):
        retry_date = formatdate(self.clock.wall_time() + 90, usegmt=True)
        transport = FakeTransport(http_error(429, {"Retry-After": retry_date}))
        client = self.client(transport)
        result = client.get_live_aircraft()
        self.assertEqual(result["status"], "RATE_LIMITED")
        self.assertGreaterEqual(result["retry_after_seconds"], 89)
        self.clock.advance(60)
        client.get_live_aircraft()
        self.assertEqual(len(transport.requests), 1)

    def test_repeated_server_failures_back_off_instead_of_fetching_each_call(self):
        transport = FakeTransport(http_error(503), http_error(503),
                                  lambda request, timeout: FakeResponse(states_payload(self.clock)))
        client = self.client(transport, poll_seconds=30.0)
        first = client.get_live_aircraft()
        self.assertEqual(first["status"], "UNAVAILABLE")
        self.assertEqual(first["error"]["code"], "HTTP_ERROR")
        self.assertGreater(first["retry_after_seconds"], 0)
        client.get_live_aircraft()
        self.assertEqual(len(transport.requests), 1)
        self.clock.advance(first["retry_after_seconds"] + 1)
        second = client.get_live_aircraft()
        self.assertEqual(len(transport.requests), 2)
        self.assertGreaterEqual(second["retry_after_seconds"], first["retry_after_seconds"])
        client.get_live_aircraft()
        self.assertEqual(len(transport.requests), 2)
        self.clock.advance(second["retry_after_seconds"] + 1)
        self.assertEqual(client.get_live_aircraft()["status"], "LIVE")
        self.assertEqual(len(transport.requests), 3)

    def test_concurrent_pollers_share_one_external_fetch(self):
        entered = threading.Event()
        release = threading.Event()

        def blocking_response(request, timeout):
            entered.set()
            if not release.wait(timeout=3):
                raise AssertionError("Unit test transport was not released")
            return FakeResponse(states_payload(self.clock))

        transport = FakeTransport(blocking_response)
        client = self.client(transport)
        with ThreadPoolExecutor(max_workers=5) as executor:
            first = executor.submit(client.get_live_aircraft)
            self.assertTrue(entered.wait(timeout=3))
            waiting = [executor.submit(client.get_live_aircraft) for _ in range(4)]
            release.set()
            results = [future.result(timeout=3) for future in [first] + waiting]
        self.assertEqual(len(transport.requests), 1)
        self.assertTrue(all(result["status"] == "LIVE" for result in results))
        self.assertTrue(all(len(result["aircraft"]) == 1 for result in results))

    def test_simultaneous_first_module_calls_construct_one_shared_client(self):
        # Observe lock contenders to guarantee the constructor stays blocked
        # until every caller has entered the initialization path. This avoids
        # timing sleeps or a race that might accidentally pass under the GIL.
        class ObservedInitializationLock:
            def __init__(self, callers):
                self.lock = threading.Lock()
                self.count_lock = threading.Lock()
                self.attempts = 0
                self.callers = callers
                self.all_attempted = threading.Event()

            def __enter__(self):
                with self.count_lock:
                    self.attempts += 1
                    if self.attempts == self.callers:
                        self.all_attempted.set()
                self.lock.acquire()
                return self

            def __exit__(self, *args):
                self.lock.release()
                return False

        callers = 5
        initialization_lock = ObservedInitializationLock(callers)
        constructor_entered = threading.Event()
        release_constructor = threading.Event()
        unit_client = mock.Mock()
        unit_client.get_live_aircraft.return_value = {
            "source": "OPENSKY", "status": "EMPTY", "aircraft": []}

        def create_unit_client():
            constructor_entered.set()
            if not release_constructor.wait(timeout=3):
                raise AssertionError("Offline client constructor was not released")
            return unit_client

        opensky._default_client.cache_clear()
        self.addCleanup(opensky._default_client.cache_clear)
        with mock.patch.object(opensky, "OpenSkyClient", side_effect=create_unit_client) as constructor, \
             mock.patch.object(opensky, "_default_client_lock", initialization_lock), \
             ThreadPoolExecutor(max_workers=callers) as executor:
            futures = [executor.submit(opensky.get_live_aircraft) for _ in range(callers)]
            try:
                self.assertTrue(constructor_entered.wait(timeout=3))
                self.assertTrue(initialization_lock.all_attempted.wait(timeout=3))
            finally:
                release_constructor.set()
            results = [future.result(timeout=3) for future in futures]
            constructor.assert_called_once_with()
        self.assertEqual(unit_client.get_live_aircraft.call_count, callers)
        self.assertTrue(all(result["status"] == "EMPTY" for result in results))


if __name__ == "__main__":
    unittest.main()
