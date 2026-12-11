# SPDX-License-Identifier: Apache-2.0
"""Combined write-then-read (smb_i2c_xfer, the DDK's xfer callback behind
DCMD_I2C_SENDRECV): always exactly one SMBus transaction."""
import unittest

from tests import smbcore as sc
from tests.base import BusTest


class I2cXfer(BusTest):
    def test_command_plus_one_byte_is_one_read_byte_data(self):
        self.bus.sim_poke(0x52, 0x10, 0x5A)
        self.assertEqual(self.bus.i2c_xfer(0x52, b"\x10", 1), (sc.SMB_OK, b"\x5a"))
        self.assertEqual((self.bus.sim_starts(), self.bus.sim_last_prot()), (1, sc.PROT_BYTE_DATA))

    def test_command_plus_two_bytes_is_read_word_data(self):
        self.bus.sim_poke(0x52, 0x20, 0x34)
        self.bus.sim_poke(0x52, 0x21, 0x12)
        self.assertEqual(self.bus.i2c_xfer(0x52, b"\x20", 2), (sc.SMB_OK, b"\x34\x12"))
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_WORD_DATA)

    def test_send_only_is_a_write(self):
        self.assertEqual(self.bus.i2c_xfer(0x53, b"\x05\x77", 0), (sc.SMB_OK, b""))
        self.assertEqual(self.bus.sim_peek(0x53, 0x05), 0x77)

    def test_receive_only_is_read_byte(self):
        self.assertEqual(self.bus.i2c_xfer(0x53, b"", 1)[0], sc.SMB_OK)
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BYTE)

    def test_nack_leaves_no_pending_command(self):
        self.assertEqual(self.bus.i2c_xfer(0x30, b"\x00", 1)[0], sc.SMB_ERR_NACK)
        self.bus.sim_poke(0x50, 0x00, 0x11)
        # A later plain receive is a read-byte, not a read with a stale command.
        self.assertEqual(self.bus.i2c_xfer(0x50, b"", 1)[0], sc.SMB_OK)
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BYTE)

    def test_unsupported_shape_is_refused(self):
        self.assertEqual(self.bus.i2c_xfer(0x50, b"\x00", 3)[0], sc.SMB_ERR_UNSUPP)


if __name__ == "__main__":
    unittest.main()
