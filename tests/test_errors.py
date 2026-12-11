# SPDX-License-Identifier: Apache-2.0
"""Error mapping and recovery: every failure ends bounded and leaves the bus usable."""
import unittest

from tests import smbcore as sc
from tests.base import BusTest


class Errors(BusTest):
    def assert_recovers(self):
        self.bus.sim_set_fault(sc.SIM_OK)
        self.assertEqual(self.bus.write_byte_data(0x50, 1, 0x5A), sc.SMB_OK)
        self.assertEqual(self.bus.read_u8("read_byte_data", 0x50, 1), (sc.SMB_OK, 0x5A))

    def test_empty_address_is_nack(self):
        self.assertEqual(self.bus.read_u8("read_byte_data", 0x30, 0)[0], sc.SMB_ERR_NACK)
        self.assertEqual(self.lib.smb_i2c_class(sc.SMB_ERR_NACK), sc.I2C_NACK)
        self.assert_recovers()

    def test_bus_error_maps_to_arbitration_lost(self):
        self.bus.sim_set_fault(sc.SIM_BUS_ERR)
        self.assertEqual(self.bus.quick(0x50, 0), sc.SMB_ERR_BUS)
        self.assertEqual(self.lib.smb_i2c_class(sc.SMB_ERR_BUS), sc.I2C_ARBL)
        self.assert_recovers()

    def test_failed_maps_to_error(self):
        self.bus.sim_set_fault(sc.SIM_FAILED)
        self.assertEqual(self.bus.quick(0x50, 0), sc.SMB_ERR_FAILED)
        self.assertEqual(self.lib.smb_i2c_class(sc.SMB_ERR_FAILED), sc.I2C_ERROR)
        self.assert_recovers()

    def test_hung_transaction_is_killed_within_poll_budget(self):
        self.bus.dev.poll_max = 25
        self.bus.sim_set_fault(sc.SIM_HANG)
        self.assertEqual(self.bus.quick(0x50, 0), sc.SMB_ERR_TIMEOUT)
        self.assertEqual(self.bus.sim_kills(), 1)
        self.assertLessEqual(self.bus.sim_status_reads(), 25 + 5)
        self.assertEqual(self.lib.smb_i2c_class(sc.SMB_ERR_TIMEOUT), sc.I2C_ERROR)
        self.assert_recovers()

    def test_stuck_busy_host_gives_named_error_not_a_hang(self):
        self.bus.dev.busy_retries = 10
        self.bus.sim_set_fault(sc.SIM_STUCK_BUSY)
        rc = self.bus.read_u8("read_byte_data", 0x50, 0)[0]
        self.assertEqual(rc, sc.SMB_ERR_BUSY)
        self.assertEqual(self.lib.smb_strerror(rc), b"host busy, reset failed")
        self.assertEqual(self.bus.sim_kills(), 1)
        self.assertEqual(self.bus.sim_starts(), 0)
        self.assertLessEqual(self.bus.sim_status_reads(), 10 + 5)

    def test_bus_reset_clears_a_stale_busy_host(self):
        self.bus.dev.poll_max = 3
        self.bus.sim_set_fault(sc.SIM_HANG)
        self.bus.quick(0x50, 0)                  # leaves a timed-out, killed transaction
        self.assertEqual(self.bus.bus_reset(), sc.SMB_OK)
        self.assert_recovers()

    def test_invalid_block_count_is_a_protocol_error(self):
        self.bus.sim_set_fault(sc.SIM_BAD_BLOCK)
        self.assertEqual(self.bus.block_read(0x50, 0), (sc.SMB_ERR_PROTO, b""))
        self.bus.sim_set_fault(sc.SIM_OK)
        self.bus.sim_poke(0x50, 0x10, 33)        # device claims more than 32 bytes
        self.assertEqual(self.bus.block_read(0x50, 0x10)[0], sc.SMB_ERR_PROTO)


if __name__ == "__main__":
    unittest.main()
