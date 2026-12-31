"""Real OpenSky state vectors, OAuth2 and a shared rate-aware transient cache.

No demo aircraft are generated here. Test transports are dependency injection
for unit tests only; production URLs and certificate validation remain fixed.
"""
from __future__ import annotations

from dataclasses import dataclass, field
from email.utils import parsedate_to_datetime
from functools import lru_cache
import json
import math
import os
from pathlib import Path
import re
import socket
import threading
import time
from urllib.error import HTTPError, URLError
from urllib.parse import urlencode
from urllib.request import HTTPRedirectHandler, Request, build_opener

STATES_URL = "https://opensky-network.org/api/states/all"
OPEN_SKY_URL = STATES_URL
TOKEN_URL = "https://auth.opensky-network.org/auth/realms/opensky-network/protocol/openid-connect/token"
MAX_RESPONSE_BYTES = 2 * 1024 * 1024
CALIBRATION = Path(__file__).resolve().parent / "assets/ltbs_prkg_calibration.json"


@dataclass(frozen=True)
class OpenSkyConfig:
    client_id: str = field(default="", repr=False)
    client_secret: str = field(default="", repr=False)
    poll_seconds: float = 30.0
    timeout_seconds: float = 8.0
    radius_km: float = 20.0
    max_age_seconds: float = 120.0

    @classmethod
    def from_environment(cls):
        values = {}
        for name, environment, default in (
            ("poll_seconds", "OPENSKY_POLL_SECONDS", 30),
            ("timeout_seconds", "OPENSKY_TIMEOUT_SECONDS", 8),
            ("radius_km", "OPENSKY_RADIUS_KM", 20),
            ("max_age_seconds", "OPENSKY_MAX_AGE_SECONDS", 120),
        ):
            try:
                values[name] = float(os.environ.get(environment, default))
            except ValueError as error:
                raise ValueError(f"{environment} must be a finite number") from error
        return cls(client_id=os.environ.get("OPENSKY_CLIENT_ID", "").strip(),
                   client_secret=os.environ.get("OPENSKY_CLIENT_SECRET", "").strip(), **values)

    def validate(self):
        for name, lower, upper in (("poll_seconds", 10, 3600), ("timeout_seconds", 1, 30),
                                   ("radius_km", 1, 200), ("max_age_seconds", 10, 3600)):
            value = getattr(self, name)
            if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value) or not lower <= value <= upper:
                raise ValueError(f"{name} must be between {lower} and {upper}")
        if bool(self.client_id) != bool(self.client_secret):
            raise ValueError("Set both OPENSKY_CLIENT_ID and OPENSKY_CLIENT_SECRET, or neither")


def bbox_from_calibration(radius_km=20.0):
    """A configurable radius around the repository's existing airport reference."""
    if not math.isfinite(radius_km) or not 1 <= radius_km <= 200:
        raise ValueError("radius_km must be between 1 and 200")
    reference = json.loads(CALIBRATION.read_text())["reference"]
    latitude, longitude = float(reference["latitude"]), float(reference["longitude"])
    latitude_span = radius_km / 111.32
    longitude_span = latitude_span / math.cos(math.radians(latitude))
    return {"lamin": round(latitude - latitude_span, 6), "lomin": round(longitude - longitude_span, 6),
            "lamax": round(latitude + latitude_span, 6), "lomax": round(longitude + longitude_span, 6)}


def _number(value, minimum=None, maximum=None):
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
        return None
    if minimum is not None and value < minimum or maximum is not None and value > maximum:
        return None
    return value


def _timestamp(value):
    value = _number(value, 0)
    return int(value) if value is not None and int(value) == value else None


def _text(value):
    return value.strip() or None if isinstance(value, str) else None


def normalize_payload(payload, bbox=None, max_age_seconds=120):
    """Convert OpenSky arrays to named SI-unit objects; never invent positions."""
    if not isinstance(payload, dict) or "states" not in payload:
        raise ValueError("OpenSky response must contain states")
    timestamp = _timestamp(payload.get("time"))
    if timestamp is None:
        raise ValueError("OpenSky response has no valid timestamp")
    states = payload["states"]
    if states is None:
        states = []
    if not isinstance(states, list):
        raise ValueError("OpenSky states must be an array or null")
    aircraft = {}
    malformed = filtered = 0
    for state in states:
        if not isinstance(state, list) or len(state) < 17 or not isinstance(state[0], str) or not re.fullmatch(r"[0-9a-fA-F]{6}", state[0]):
            malformed += 1
            continue
        icao24 = state[0].lower()
        latitude = _number(state[6], -90, 90)
        longitude = _number(state[5], -180, 180)
        positioned = latitude is not None and longitude is not None
        last_contact = _timestamp(state[4])
        if last_contact is not None and timestamp - last_contact > max_age_seconds:
            filtered += 1
            continue
        if bbox and positioned and not (bbox["lamin"] <= latitude <= bbox["lamax"] and bbox["lomin"] <= longitude <= bbox["lomax"]):
            filtered += 1
            continue
        ground = state[8] if isinstance(state[8], bool) else None
        barometric = _number(state[7])
        geometric = _number(state[13])
        heading = _number(state[10], 0, 360)
        record = {
            "icao24": icao24, "callsign": _text(state[1]), "origin_country": _text(state[2]),
            "time_position": _timestamp(state[3]), "last_contact": last_contact,
            "latitude": latitude, "longitude": longitude, "position_valid": positioned,
            "altitude": barometric if barometric is not None else geometric,
            "baro_altitude": barometric, "geo_altitude": geometric,
            "on_ground": ground, "velocity": _number(state[9], 0),
            "heading": 0 if heading == 360 else heading, "vertical_rate": _number(state[11]),
            "squawk": _text(state[14]), "position_source": _number(state[16], 0, 3),
            "source": "OPENSKY", "status": "GROUND" if ground is True else "AIRBORNE" if ground is False else "UNKNOWN",
        }
        previous = aircraft.get(icao24)
        if previous is None or (last_contact or 0) > (previous["last_contact"] or 0):
            aircraft[icao24] = record
    if states and malformed == len(states):
        raise ValueError("OpenSky response contains no structurally valid state vectors")
    return {"timestamp": timestamp, "aircraft": [aircraft[key] for key in sorted(aircraft)],
            "dropped_states": malformed + filtered}


class _NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, request, fp, code, message, headers, newurl):
        # Do not forward a bearer token or a client-secret POST to another URL.
        return None


class OpenSkyClient:
    def __init__(self, config=None, opener=None, monotonic=time.monotonic, wall_time=time.time):
        self.config = config or OpenSkyConfig.from_environment()
        self._configuration_error = None
        try:
            self.config.validate()
        except ValueError as error:
            self._configuration_error = str(error)
        self.bbox = bbox_from_calibration(self.config.radius_km if not self._configuration_error else 20)
        self._open = opener or build_opener(_NoRedirect()).open
        self._monotonic = monotonic
        self._wall_time = wall_time
        self._lock = threading.Lock()
        self._token = None
        self._token_expires = 0.0
        self._data = None
        self._next_fetch = 0.0
        self._failures = 0
        self._last_success = None

    @property
    def auth_mode(self):
        if self._configuration_error:
            return "configuration_error"
        return "oauth2" if self.config.client_id else "anonymous"

    def _json_request(self, request, deadline):
        remaining = deadline - self._monotonic()
        if remaining <= 0:
            raise TimeoutError("OpenSky request deadline elapsed")
        with self._open(request, timeout=min(self.config.timeout_seconds, remaining)) as response:
            status = getattr(response, "status", 200)
            if status != 200:
                raise HTTPError(request.full_url, status, "OpenSky request failed", response.headers, None)
            body = response.read(MAX_RESPONSE_BYTES + 1)
            if len(body) > MAX_RESPONSE_BYTES:
                raise ValueError("OpenSky response exceeds size limit")
            return json.loads(body), response.headers

    def _get_token(self, deadline, force=False):
        if not force and self._token and self._monotonic() < self._token_expires:
            return self._token
        request = Request(TOKEN_URL, data=urlencode({"grant_type": "client_credentials",
            "client_id": self.config.client_id, "client_secret": self.config.client_secret}).encode(),
            headers={"Content-Type": "application/x-www-form-urlencoded", "Accept": "application/json", "User-Agent": "DAL-RAMOS/1.0"}, method="POST")
        payload, _headers = self._json_request(request, deadline)
        token = payload.get("access_token") if isinstance(payload, dict) else None
        expires = _number(payload.get("expires_in", 1800), 1) if isinstance(payload, dict) else None
        if not isinstance(token, str) or not token or expires is None or any(ord(c) < 32 for c in token):
            raise ValueError("OpenSky token response is malformed")
        self._token = token
        self._token_expires = self._monotonic() + expires - min(30, expires / 10)
        return token

    def _fetch(self, deadline):
        headers = {"Accept": "application/json", "User-Agent": "DAL-RAMOS/1.0"}
        if self.auth_mode == "oauth2":
            headers["Authorization"] = "Bearer " + self._get_token(deadline)
        url = STATES_URL + "?" + urlencode(self.bbox)
        try:
            return self._json_request(Request(url, headers=headers), deadline)
        except HTTPError as error:
            if error.code != 401 or self.auth_mode != "oauth2":
                raise
            error.close()
            self._token = None
            headers["Authorization"] = "Bearer " + self._get_token(deadline, force=True)
            # Exactly one retry; persistent authentication errors enter backoff.
            return self._json_request(Request(url, headers=headers), deadline)

    def _retry_after(self, headers):
        waits = []
        for name in ("Retry-After", "X-Rate-Limit-Retry-After-Seconds"):
            value = headers.get(name) if headers else None
            if value is None:
                continue
            try:
                seconds = float(value)
            except (TypeError, ValueError):
                try:
                    seconds = parsedate_to_datetime(value).timestamp() - self._wall_time()
                except (TypeError, ValueError, OverflowError):
                    continue
            if math.isfinite(seconds) and seconds >= 0:
                waits.append(seconds)
        return max(waits, default=0)

    def _envelope(self, status, error=None, **values):
        return {"source": "OPENSKY", "mode": "live", "timestamp": None, "aircraft": [],
                "available": status in ("LIVE", "EMPTY"), "status": status,
                "stale": error is not None and self._last_success is not None,
                "auth_mode": self.auth_mode, "error": error,
                "bbox": self.bbox, "poll_seconds": self.config.poll_seconds if not self._configuration_error else 30,
                "last_success_at": self._last_success, "fetched_at": self._wall_time(),
                "dropped_states": 0, **values}

    def _current(self):
        result = dict(self._data)
        result["retry_after_seconds"] = max(0, math.ceil(self._next_fetch - self._monotonic()))
        # Cached observations age out; they cannot remain live indefinitely.
        if result["available"]:
            current = self._wall_time()
            result["aircraft"] = [record for record in result["aircraft"]
                                  if record["last_contact"] is None or current - record["last_contact"] <= self.config.max_age_seconds]
            result["status"] = "LIVE" if result["aircraft"] else "EMPTY"
        return result

    def get_live_aircraft(self):
        with self._lock:
            now = self._monotonic()
            if self._data is not None and now < self._next_fetch:
                return self._current()
            if self._configuration_error:
                self._next_fetch = now + 30
                self._data = self._envelope("UNAVAILABLE", {"code": "CONFIGURATION_ERROR", "message": self._configuration_error})
                return self._current()
            failure = None
            retry_after = 0
            try:
                payload, _headers = self._fetch(now + self.config.timeout_seconds)
                normalized = normalize_payload(payload, bbox=self.bbox, max_age_seconds=self.config.max_age_seconds)
                self._failures = 0
                self._last_success = self._wall_time()
                self._next_fetch = self._monotonic() + self.config.poll_seconds
                self._data = self._envelope("LIVE" if normalized["aircraft"] else "EMPTY", **normalized)
                return self._current()
            except HTTPError as error:
                retry_after = self._retry_after(error.headers)
                if error.code == 429:
                    code, message = "RATE_LIMITED", "OpenSky rate limit reached; waiting before retry."
                elif error.code in (401, 403):
                    code = "AUTHENTICATION_REQUIRED" if self.auth_mode == "anonymous" else "AUTHENTICATION_FAILED"
                    message = "OpenSky access was denied. Configure OAuth2 client credentials or check account access."
                else:
                    code, message = "HTTP_ERROR", "OpenSky returned an unsuccessful HTTP response."
                failure = {"code": code, "message": message, "http_status": error.code}
                error.close()
            except (TimeoutError, socket.timeout):
                failure = {"code": "TIMEOUT", "message": "OpenSky request timed out."}
            except URLError as error:
                timeout = isinstance(error.reason, (TimeoutError, socket.timeout))
                failure = {"code": "TIMEOUT" if timeout else "NETWORK_ERROR",
                           "message": "OpenSky request timed out." if timeout else "OpenSky could not be reached from this server."}
            except (ValueError, UnicodeDecodeError, TypeError, KeyError):
                failure = {"code": "MALFORMED_DATA", "message": "OpenSky returned malformed data."}
            except OSError:
                failure = {"code": "NETWORK_ERROR", "message": "OpenSky network request failed."}
            self._failures += 1
            backoff = min(300, self.config.poll_seconds * 2 ** min(self._failures - 1, 10))
            self._next_fetch = self._monotonic() + max(backoff, retry_after)
            status = "RATE_LIMITED" if failure["code"] == "RATE_LIMITED" else "UNAVAILABLE"
            self._data = self._envelope(status, failure)
            return self._current()


@lru_cache(maxsize=1)
def _default_client():
    return OpenSkyClient()


_default_client_lock = threading.Lock()


def get_live_aircraft():
    try:
        # lru_cache alone can construct twice during simultaneous first requests.
        with _default_client_lock:
            client = _default_client()
        return client.get_live_aircraft()
    except ValueError:
        # A malformed environment value must not crash the local HTTP endpoint.
        return {"source": "OPENSKY", "mode": "live", "timestamp": None, "aircraft": [],
                "available": False, "stale": False, "status": "UNAVAILABLE", "auth_mode": "configuration_error",
                "error": {"code": "CONFIGURATION_ERROR", "message": "Invalid OpenSky environment configuration."},
                "retry_after_seconds": 30, "poll_seconds": 30, "bbox": None,
                "last_success_at": None, "fetched_at": time.time(), "dropped_states": 0}
