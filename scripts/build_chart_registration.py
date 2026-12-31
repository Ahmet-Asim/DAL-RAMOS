#!/usr/bin/env python3
"""Rebuild the supplemental chart registration (maintenance only).

Requires NumPy and SciPy. Runtime/server/build do not require these packages.
Display anchors below were read from the supplied ltbs_prkg.png parking chart.
They describe printed chart positions, including enlarged insets, not surveyed
coordinates. Geographical coordinates and stand identity come from stands.csv;
the original nine route endpoints and legacy calibration remain unchanged.
"""
import csv
import json
from pathlib import Path
import re

import numpy as np
from scipy.spatial import Delaunay

ROOT = Path(__file__).resolve().parents[1]
ANCHORS = {
    "1": [643, 493], "2": [638, 524], "3": [631, 553], "4": [623, 583],
    "5": [615, 613], "6": [608, 643], "7": [599, 675], "8": [592, 704], "9": [585, 733],
    "10": [572, 859], "11": [563, 895], "12": [556, 931], "13": [548, 968],
    "14": [539, 1005], "15": [530, 1041], "16": [519, 1076], "17": [508, 1118], "18": [497, 1157],
    "19": [331, 1167], "20": [319, 1142], "21": [321, 1119], "22": [327, 1094],
    "23": [356, 1076], "24": [347, 1026], "25": [369, 984], "26": [379, 939],
    "27": [387, 908], "28": [396, 878], "29": [404, 844], "30": [358, 790],
    "31": [440, 654], "32": [461, 611], "33": [477, 583], "34": [486, 553],
    "35": [493, 523], "36": [496, 494], "37": [505, 454], "38": [515, 415],
    "39": [523, 375], "40": [524, 316], "41": [557, 267], "42": [563, 232],
    "43": [570, 199], "44": [579, 163], "45": [590, 126],
    "46": [246, 130], "47": [305, 146], "48": [339, 158],
    "30A": [386, 764], "30B": [394, 813], "31A": [456, 633], "31B": [442, 679],
    "31C": [451, 706], "40A": [552, 298], "40B": [528, 342],
    "46A": [146, 215], "46B": [183, 225], "46C": [221, 237], "46D": [259, 247], "46E": [297, 258],
    "47A": [221, 86], "47B": [254, 97], "47C": [289, 107], "47D": [323, 118], "47E": [356, 128],
    "55A": [1038, 460], "55B": [1075, 473], "55C": [1113, 486],
    "56D": [1024, 512], "56E": [1061, 526], "56F": [1098, 540],
    "56A": [997, 604], "56B": [1034, 618], "56C": [1071, 632],
    "57A": [981, 665], "57B": [1018, 680], "57C": [1055, 695],
}


def dms(value):
    degrees, minutes, seconds = map(float, re.findall(r"[\d.]+", value))
    result = degrees + minutes / 60 + seconds / 3600
    return -result if value.endswith(("S", "W")) else result


def main():
    with (ROOT / "data/airport/stands.csv").open(newline="") as stream:
        stands = {row["stand_id"]: row for row in csv.DictReader(stream)}
    geometry = json.loads((ROOT / "web/assets/taxiway_geometry.json").read_text())
    with (ROOT / "data/airport/taxi/nodes.csv").open(newline="") as stream:
        nodes = {row["id"][6:]: row for row in csv.DictReader(stream) if row["id"].startswith("STAND_")}
    positions = dict(ANCHORS)
    for group in ("A1", "B1"):
        for stand_id, points in geometry[group]["stands"].items():
            positions[stand_id] = points[-1]
    assert set(positions) == set(stands) and len(positions) == 86
    reference = {"latitude": 36.72, "longitude": 28.7925}
    # Widely separated, non-inset anchors constrain geographic projection.
    control_ids = ["1", "9", "10", "18", "21", "29", "32", "36", "40", "45"] + [str(i) for i in range(49, 58)]
    controls = []
    for stand_id in control_ids:
        row = stands[stand_id]
        latitude, longitude = dms(row["latitude"]), dms(row["longitude"])
        if stand_id in nodes:
            latitude, longitude = float(nodes[stand_id]["latitude"]), float(nodes[stand_id]["longitude"])
        controls.append(dict(id=stand_id, latitude=latitude, longitude=longitude,
                             x=positions[stand_id][0], y=positions[stand_id][1]))
    geographic = np.array([[p["latitude"] - reference["latitude"], p["longitude"] - reference["longitude"]] for p in controls])
    pixels = np.array([[p["x"], p["y"]] for p in controls])
    affine = np.linalg.lstsq(np.column_stack((geographic, np.ones(len(controls)))), pixels, rcond=None)[0]
    triangulation = Delaunay(geographic)
    data = {
        "metadata": {
            "source": "ESTIMATED_FROM_AIP_GEOMETRY", "validated": False,
            "method": "Piecewise affine interpolation of non-inset chart control points; affine fallback outside their convex hull",
            "provenance": "Display anchors read from repository ltbs_prkg.png; geographic coordinates from stands.csv and taxi/nodes.csv",
            "limitation": "Schematic chart registration, not surveyed georeferencing. Insets are display-only and excluded from live projection.",
            "legacy_calibration_preserved": "ltbs_prkg_calibration.json",
        },
        "width": 1404, "height": 1384, "reference": reference,
        "affine": {"x": affine[:, 0].tolist(), "y": affine[:, 1].tolist()},
        "control_points": controls, "triangles": triangulation.simplices.tolist(),
        "stand_positions": {key: {"x": point[0], "y": point[1],
            "inset": key in {"46", "47", "48"} or any(key.startswith(prefix) and key != prefix for prefix in ("46", "47", "55", "56", "57"))}
            for key, point in positions.items()},
    }
    destination = ROOT / "web/assets/chart_registration.json"
    destination.write_text(json.dumps(data, indent=2) + "\n")
    print(f"Wrote {len(positions)} stand positions, {len(controls)} control points; all provisional.")


if __name__ == "__main__":
    main()
