# SPDX-License-Identifier: Apache-2.0
import ctypes
import unittest

from tests import smbcore as sc


class CoreBasics(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lib = sc.load()

    def bind(self, space, base=0x700):
        dev = sc.SmbDev()
        rc = self.lib.smb_bind(ctypes.byref(dev), ctypes.byref(space.hw), base)
        return dev, rc

    def test_bind_rejects_zero_base(self):
        _, rc = self.bind(sc.PortSpace(), base=0)
        self.assertEqual(rc, sc.SMB_ERR_ARG)

    def test_bind_rejects_null_hardware(self):
        dev = sc.SmbDev()
        self.assertEqual(self.lib.smb_bind(ctypes.byref(dev), None, 0x700), sc.SMB_ERR_ARG)

    def test_probe_rejects_floating_bus(self):
        dev, rc = self.bind(sc.PortSpace(fill=0xFF))
        self.assertEqual(rc, sc.SMB_OK)
        self.assertEqual(self.lib.smb_probe(ctypes.byref(dev)), sc.SMB_ERR_NODEV)

    def test_probe_accepts_idle_controller(self):
        dev, rc = self.bind(sc.PortSpace(fill=0x00))
        self.assertEqual(rc, sc.SMB_OK)
        self.assertEqual(self.lib.smb_probe(ctypes.byref(dev)), sc.SMB_OK)

    def test_probe_does_not_write(self):
        space = sc.PortSpace()
        dev, _ = self.bind(space)
        self.lib.smb_probe(ctypes.byref(dev))
        self.assertEqual(space.writes, [])

    def test_every_status_has_a_name(self):
        for code in range(sc.SMB_STATUS_MIN, sc.SMB_OK + 1):
            self.assertNotEqual(self.lib.smb_strerror(code), b"unknown status", code)
        self.assertEqual(self.lib.smb_strerror(-99), b"unknown status")


if __name__ == "__main__":
    unittest.main()
