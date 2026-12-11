# SPDX-License-Identifier: Apache-2.0
"""Several threads sharing one controller (src/core/smbus_bus.c): every
transaction runs under the bus mutex, so register accesses of two
transactions never interleave and no thread reads another thread's data.
The threads are C threads (tests/sim/sim_stress.c); ctypes releases the GIL
for the call, so they really run at the same time."""
import ctypes
import unittest

from tests import smbcore as sc


class StressResult(ctypes.Structure):
    _fields_ = [("ops", ctypes.c_uint), ("errors", ctypes.c_uint),
                ("mismatches", ctypes.c_uint), ("overlaps", ctypes.c_uint)]


class BusThreadsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        lib = sc.load()
        lib.sim_stress.argtypes = [ctypes.c_uint, ctypes.c_uint, ctypes.POINTER(StressResult)]
        lib.sim_stress.restype = ctypes.c_int
        cls.lib = lib

    def run_stress(self, threads, iters):
        res = StressResult()
        rc = self.lib.sim_stress(threads, iters, ctypes.byref(res))
        self.assertEqual(rc, 0)
        return res

    def test_two_threads_never_interleave(self):
        r = self.run_stress(2, 2000)
        self.assertEqual(r.ops, 4000)
        self.assertEqual((r.errors, r.mismatches, r.overlaps), (0, 0, 0))

    def test_eight_threads_never_interleave(self):
        r = self.run_stress(8, 1000)
        self.assertEqual(r.ops, 8000)
        self.assertEqual((r.errors, r.mismatches, r.overlaps), (0, 0, 0))

    def test_bad_thread_count_refused(self):
        res = StressResult()
        self.assertEqual(self.lib.sim_stress(0, 10, ctypes.byref(res)), -1)
        self.assertEqual(self.lib.sim_stress(9, 10, ctypes.byref(res)), -1)


if __name__ == "__main__":
    unittest.main()
