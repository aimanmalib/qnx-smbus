# SPDX-License-Identifier: Apache-2.0
"""Shared fixture: a fresh simulated PIIX4 bus for every test."""
import unittest

from tests import smbcore as sc


class BusTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lib = sc.load()

    def setUp(self):
        self.bus = sc.Bus(self.lib)
        self.addCleanup(self.bus.close)
