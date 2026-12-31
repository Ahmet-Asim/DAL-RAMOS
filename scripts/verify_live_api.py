#!/usr/bin/env python3
"""Exercise the real /api/live-aircraft HTTP chain once; never substitutes fixtures.

Exit 0 validates the internal normalized contract (including an honest failure
response). --require-available additionally requires successful OpenSky access.
The JSON report states external verification separately from contract checks.
"""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import sys
import threading
from http.server import ThreadingHTTPServer
from urllib.error import HTTPError
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "web"))
from opensky import OpenSkyClient, STATES_URL
from server import Application, make_handler


class RecordedClient(OpenSkyClient):
    def __init__(self):
        super().__init__()
        self.attempts = []

    def _json_request(self, request, deadline):
        attempt = {"endpoint": request.full_url, "method": request.get_method()}
        self.attempts.append(attempt)
        try:
            data, headers = super()._json_request(request, deadline)
            attempt["http_status"] = 200
            return data, headers
        except HTTPError as error:
            attempt["http_status"] = error.code
            attempt["response_headers"] = {key: error.headers[key] for key in
                ("Date", "Content-Type", "Server", "Retry-After", "X-Rate-Limit-Retry-After-Seconds") if key in error.headers}
            if request.full_url.startswith(STATES_URL):
                excerpt = error.read(800).decode("utf-8", errors="replace")
                for secret in (self.config.client_id, self.config.client_secret, self._token):
                    if secret:
                        excerpt = excerpt.replace(secret, "[REDACTED]")
                attempt["error_excerpt"] = excerpt[:400]
            raise
        except Exception as error:
            attempt["transport_error"] = type(error).__name__
            raise


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path)
    parser.add_argument("--require-available", action="store_true")
    args = parser.parse_args()
    client = RecordedClient()
    application = Application(live_provider=client.get_live_aircraft)
    server = ThreadingHTTPServer(("127.0.0.1", 0), make_handler(application))
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        endpoint = f"http://127.0.0.1:{server.server_port}/api/live-aircraft"
        with urlopen(endpoint, timeout=35) as response:
            status = response.status
            normalized = json.load(response)
    finally:
        server.shutdown()
        server.server_close()
    required = {"source", "mode", "status", "available", "aircraft", "error", "retry_after_seconds", "auth_mode"}
    contract_ok = (status == 200 and isinstance(normalized, dict) and required <= normalized.keys()
                   and isinstance(normalized["aircraft"], list) and normalized["source"] == "OPENSKY")
    report = {"checked_at_utc": datetime.now(timezone.utc).isoformat(),
              "external_endpoint": STATES_URL, "internal_endpoint": "/api/live-aircraft",
              "internal_http_status": status, "normalized_contract_verified": contract_ok,
              "real_external_request_attempted": bool(client.attempts),
              "external_access_verified": bool(normalized.get("available")),
              "real_aircraft_observed": len(normalized.get("aircraft", [])),
              "auth_mode": client.auth_mode, "attempts": client.attempts, "normalized_response": normalized,
              "frontend_verification": "See validation report; DOM fixture tests are separate from real-aircraft observation."}
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    return 0 if contract_ok and (not args.require_available or normalized.get("available")) else 1


if __name__ == "__main__":
    raise SystemExit(main())
