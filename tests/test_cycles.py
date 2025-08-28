import unittest

from model import cycles


class CycleModelTest(unittest.TestCase):
    def test_job_formula(self):
        self.assertEqual(cycles.job_cycles(4, 37), 37 + 2 * 4 + 1)
        self.assertEqual(cycles.job_cycles(1, 0), 3)  # N=1: no flush

    def test_old_flush_matches_milestone_03_measurements(self):
        # Milestone 03 measured K + 3N + 1 with FLUSH = 2N-1, e.g. N=4,K=37 -> 50, N=8,K=8 -> 33.
        self.assertEqual(cycles.job_cycles(4, 37, flush=2 * 4 - 1), 50)
        self.assertEqual(cycles.job_cycles(8, 8, flush=2 * 8 - 1), 33)

    def test_tiling_and_utilization(self):
        self.assertEqual(cycles.gemm_cycles(4, 5, 9, 10), 2 * 3 * (10 + 9))
        self.assertAlmostEqual(cycles.utilization(4, 4, 4, 1000), 1000 / 1009)
        self.assertLess(cycles.utilization(4, 5, 4, 1000), 0.7)  # 5 rows waste a whole tile row


if __name__ == "__main__":
    unittest.main()
