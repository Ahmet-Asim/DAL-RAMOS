#!/usr/bin/env python3
"""Build the native backend, start the local dashboard and open a browser."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import threading
import webbrowser
from http.server import ThreadingHTTPServer

PROJECT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PROJECT / "web"))
from server import Application, make_handler


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--db", type=Path)
    parser.add_argument("--build-dir", type=Path, default=PROJECT / "build")
    parser.add_argument("--binary", type=Path, help="Use an already-built backend, without rebuilding")
    parser.add_argument("--no-browser", action="store_true")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("port must be from 1 to 65535")
    try:
        binary = args.binary or (Path(os.environ["DAL_RAMOS_BINARY"]) if os.environ.get("DAL_RAMOS_BINARY") else None)
        if binary is None:
            cmake = shutil.which("cmake")
            if not cmake:
                raise RuntimeError("CMake 3.20+ is required. See README.md for prerequisites.")
            build = args.build_dir.resolve()
            subprocess.run([cmake, "-S", str(PROJECT), "-B", str(build),
                            "-DBUILD_TESTING=OFF", "-DCMAKE_BUILD_TYPE=Release"], check=True)
            subprocess.run([cmake, "--build", str(build), "--config", "Release", "--parallel"], check=True)
            name = "esb_ramos.exe" if os.name == "nt" else "esb_ramos"
            binary = next((file for file in (build / name, build / "Release" / name) if file.is_file()), None)
        if binary is None or not binary.is_file():
            raise RuntimeError("C++ backend executable not found after build.")
        app = Application(database=args.db, binary=binary.resolve())
        app.initialize()
        with ThreadingHTTPServer(("127.0.0.1", args.port), make_handler(app)) as server:
            url = f"http://localhost:{args.port}"
            print(f"DAL-RAMOS: {url}\nKeep this window open. Ctrl+C stops the dashboard.", flush=True)
            if not args.no_browser:
                opener = threading.Timer(0.5, webbrowser.open, args=(url,))
                opener.daemon = True
                opener.start()
            server.serve_forever()
        return 0
    except KeyboardInterrupt:
        return 0
    except Exception as error:
        print(f"DAL-RAMOS could not start: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
