"""Behavioral CLI/database tests. Every test owns an isolated SQLite database."""
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BINARY = Path(os.environ.get("DAL_RAMOS_BINARY", ROOT / "build" / "esb_ramos"))


class PersistenceTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.database = str(Path(self.directory.name) / "operations.db")
        self.environment = dict(os.environ, DAL_RAMOS_DB=self.database)
        self.cli("reset")
        self.cli("normal")

    def cli(self, *arguments, ok=True):
        result = subprocess.run([str(BINARY), *map(str, arguments)], cwd=ROOT,
                                env=self.environment, capture_output=True, text=True, timeout=15)
        if ok:
            self.assertEqual(result.returncode, 0, result.stderr)
        else:
            self.assertNotEqual(result.returncode, 0)
        return result

    def rows(self, sql):
        with sqlite3.connect(self.database) as connection:
            connection.row_factory = sqlite3.Row
            return [dict(row) for row in connection.execute(sql)]

    def live(self):
        return json.loads(self.cli("live").stdout)

    def test_metrics_and_paths_survive_process_restart(self):
        run = self.rows("SELECT * FROM optimization_runs ORDER BY id DESC LIMIT 1")[0]
        self.assertEqual(run["total_cost"], 216)
        self.assertGreater(run["estimated_total_distance_m"], 0)
        assignments = self.rows("SELECT * FROM assignments WHERE run_id=(SELECT MAX(id) FROM optimization_runs)")
        self.assertEqual(len(assignments), 4)
        for assignment in assignments:
            arrival = json.loads(assignment["arrival_route_json"])
            departure = json.loads(assignment["departure_route_json"])
            self.assertEqual(arrival["nodes"][0], "RWY_F")
            self.assertEqual(arrival["nodes"][-1], "STAND_" + assignment["stand_id"])
            self.assertEqual(departure["nodes"], list(reversed(arrival["nodes"])))
            self.assertGreater(assignment["estimated_round_trip_m"], 0)
            self.assertEqual(assignment["geometry_source"], "ESTIMATED_FROM_AIP_GEOMETRY")
            self.assertFalse(arrival["geometry_validated"])
            self.assertEqual(assignment["route_status"], "PROVISIONAL")
        self.assertEqual(len(self.live()["stands"]), 86)

    def test_delay_and_closed_stand_restore_and_reset(self):
        before = {f["flight"]: f for f in self.live()["flights"]}
        self.cli("close-stand", "55")
        self.cli("delay-flight", "PC2222", 10)
        after = self.live()
        flight = next(f for f in after["flights"] if f["flight"] == "PC2222")
        self.assertEqual(flight["arrival"], before["PC2222"]["arrival"] + 10)
        self.assertEqual(flight["departure"], before["PC2222"]["departure"] + 10)
        self.assertTrue(next(s for s in after["stands"] if s["stand_id"] == "55")["closed"])
        self.cli("reset")
        reset = self.live()
        self.assertFalse(any(s["closed"] for s in reset["stands"]))
        self.assertEqual({f["flight"]: f for f in reset["flights"]}, before)

    def test_reverse_unblock_restores_route_and_cost(self):
        self.cli("block-taxiway", "F_B1", "APRON_B1")
        run = self.rows("SELECT * FROM optimization_runs ORDER BY id DESC LIMIT 1")[0]
        self.assertEqual(run["total_cost"], 224)
        for a in self.rows("SELECT * FROM assignments WHERE run_id=(SELECT MAX(id) FROM optimization_runs)"):
            self.assertIn("APRON_A1", json.loads(a["arrival_route_json"])["nodes"])
        self.cli("unblock-taxiway", "APRON_B1", "F_B1")
        self.assertEqual(self.rows("SELECT * FROM blocked_taxiways"), [])
        self.cli("normal")  # A new process must not restore the old block.
        self.assertEqual(self.rows("SELECT total_cost FROM optimization_runs ORDER BY id DESC LIMIT 1")[0]["total_cost"], 216)

    def test_infeasible_run_cannot_reuse_old_assignments(self):
        for stand in range(49, 58):
            self.cli("close-stand", stand)
        last = self.rows("SELECT * FROM optimization_runs ORDER BY id DESC LIMIT 1")[0]
        self.assertEqual(last["feasible"], 0)
        self.assertEqual(self.rows("SELECT * FROM assignments WHERE run_id=(SELECT MAX(id) FROM optimization_runs)"), [])
        self.assertEqual(len(self.rows("SELECT * FROM flights WHERE run_id=(SELECT MAX(id) FROM optimization_runs)")), 4)

    def test_invalid_operations_do_not_mutate_state(self):
        before = self.live()
        self.cli("close-stand", "999", ok=False)
        self.cli("delay-flight", "PC2222", 2147483647, ok=False)
        self.cli("advance", 2147483647, ok=False)
        self.assertEqual(self.live(), before)
        self.assertEqual(self.rows("SELECT * FROM events"), [])


if __name__ == "__main__":
    unittest.main()
