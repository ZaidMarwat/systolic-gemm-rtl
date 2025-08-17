import unittest

import numpy as np

from model import golden


class GoldenTest(unittest.TestCase):
    def test_small_hand_case(self):
        a = np.array([[1, -2], [3, 4]], dtype=np.int8)
        b = np.array([[5, 6], [-7, 8]], dtype=np.int8)
        np.testing.assert_array_equal(golden.gemm_int8(a, b), [[19, -10], [-13, 50]])

    def test_extremes_do_not_wrap_at_int8_or_int16(self):
        a = np.full((1, 1000), -128, dtype=np.int8)
        b = np.full((1000, 1), -128, dtype=np.int8)
        self.assertEqual(int(golden.gemm_int8(a, b)[0, 0]), 16384 * 1000)

    def test_random_operands_hit_corners(self):
        a, b = golden.random_operands(16, 16, 64, np.random.default_rng(0), extreme_frac=0.2)
        self.assertTrue((a == -128).any() and (a == 127).any())
        self.assertEqual(a.dtype, np.int8)


if __name__ == "__main__":
    unittest.main()
