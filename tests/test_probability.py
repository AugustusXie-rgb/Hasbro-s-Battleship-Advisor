#!/usr/bin/env python3
"""Probability-engine tests for known Battleship board states."""

from __future__ import annotations

import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / "native"
CLI = NATIVE / "bs_cli"


def build_cli() -> None:
    subprocess.check_call(
        ["gcc", "-O2", "-std=c11", "-o", str(CLI), str(NATIVE / "cli.c"), str(NATIVE / "engine.c"), "-lm"],
        cwd=NATIVE,
    )


def run_cli(*args: str) -> str:
    return subprocess.check_output([str(CLI), *args], text=True)


def parse_grid(output: str) -> list[list[float | None]]:
    lines = [line for line in output.strip().splitlines() if line.strip()]
    grid_lines = lines[1:]
    grid: list[list[float | None]] = []
    for line in grid_lines:
        row: list[float | None] = []
        for token in line.split():
            row.append(None if token == "---" else float(token))
        grid.append(row)
    return grid


class ProbabilityEngineTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        build_cli()

    def test_empty_board_center_hotter_than_corner(self) -> None:
        out = run_cli()
        self.assertIn("exact=1", out)
        grid = parse_grid(out)
        self.assertAlmostEqual(grid[0][0], 8.0, delta=0.2)
        self.assertAlmostEqual(grid[4][4], 21.4, delta=0.2)
        self.assertGreater(grid[4][4], grid[0][0])
        self.assertGreater(grid[5][5], grid[9][9])

    def test_after_miss_cell_closed_and_neighbors_drop(self) -> None:
        empty = parse_grid(run_cli())
        after = parse_grid(run_cli("--miss", "E5"))
        self.assertIsNone(after[4][4])
        self.assertIsNotNone(after[4][5])
        self.assertLess(after[4][5], empty[4][4])
        self.assertLess(after[3][4], empty[3][4] + 1.5)

    def test_after_hit_adjacent_cells_rise(self) -> None:
        empty = parse_grid(run_cli())
        out = run_cli("--hit", "E5")
        self.assertIn("mode=target", out)
        after = parse_grid(out)
        self.assertIsNone(after[4][4])
        adjacent = [after[4][3], after[4][5], after[3][4], after[5][4]]
        self.assertTrue(all(v is not None and v > 30.0 for v in adjacent))
        self.assertGreater(max(adjacent), empty[4][4])
        self.assertGreater(after[4][3], after[0][0])

    def test_after_sunk_ship_cells_close_and_fleet_shrinks(self) -> None:
        out = run_cli("--sunk", "4", "A1", "--sunk", "4", "A2")
        after = parse_grid(out)
        self.assertIsNone(after[0][0])
        self.assertIsNone(after[0][1])
        self.assertIsNotNone(after[9][9])
        self.assertGreater(after[4][4], after[0][2])
        self.assertIn("mode=hunt", out)


if __name__ == "__main__":
    unittest.main()
