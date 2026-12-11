# SPDX-License-Identifier: Apache-2.0
"""I2C send / receive requests mapped onto SMBus (docs/decisions/0002)."""
import unittest

from tests import smbcore as sc
from tests.base import BusTest


class I2cMapping(BusTest):
    def send(self, addr, data, stop=1):
        return self.bus.i2c_send(addr, data, len(data), stop)

    def test_send_one_byte_is_send_byte(self):
        self.assertEqual(self.send(0x50, b"\x07"), sc.SMB_OK)
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BYTE)

    def test_send_two_bytes_is_write_byte_data(self):
        self.assertEqual(self.send(0x54, b"\x10\x99"), sc.SMB_OK)
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BYTE_DATA)
        self.assertEqual(self.bus.sim_peek(0x54, 0x10), 0x99)

    def test_send_three_bytes_is_write_word_data(self):
        self.assertEqual(self.send(0x54, b"\x20\x34\x12"), sc.SMB_OK)
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_WORD_DATA)
        self.assertEqual([self.bus.sim_peek(0x54, 0x20), self.bus.sim_peek(0x54, 0x21)], [0x34, 0x12])

    def test_send_four_to_33_bytes_is_block_write(self):
        self.assertEqual(self.send(0x55, b"\x00" + bytes(32)), sc.SMB_OK)
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BLOCK)
        self.assertEqual(self.send(0x55, b"\x00" + bytes(33)), sc.SMB_ERR_UNSUPP)

    def test_command_then_receive_one_is_read_byte_data(self):
        self.bus.sim_poke(0x56, 0x33, 0xC3)
        self.assertEqual(self.send(0x56, b"\x33", stop=0), sc.SMB_OK)
        self.assertEqual(self.bus.sim_starts(), 0)         # nothing on the bus yet
        self.assertEqual(self.bus.i2c_recv(0x56, 1), (sc.SMB_OK, b"\xc3"))
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BYTE_DATA)

    def test_command_then_receive_two_is_read_word_data(self):
        self.send(0x56, b"\x40\xcd\xab")
        self.send(0x56, b"\x40", stop=0)
        self.assertEqual(self.bus.i2c_recv(0x56, 2), (sc.SMB_OK, b"\xcd\xab"))
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_WORD_DATA)

    def test_plain_receive_one_is_receive_byte(self):
        self.bus.sim_poke(0x50, 0x05, 0x77)
        self.send(0x50, b"\x05")
        self.assertEqual(self.bus.i2c_recv(0x50, 1), (sc.SMB_OK, b"\x77"))
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BYTE)

    def test_zero_length_transfers_are_quick_commands(self):
        self.assertEqual(self.send(0x50, b""), sc.SMB_OK)
        self.assertEqual(self.bus.i2c_recv(0x30, 0)[0], sc.SMB_ERR_NACK)
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_QUICK)

    def test_shapes_without_smbus_equivalent_are_refused(self):
        self.assertEqual(self.bus.i2c_recv(0x50, 3)[0], sc.SMB_ERR_UNSUPP)   # raw multi-byte read
        self.assertEqual(self.send(0x50, b"\x01\x02", stop=0), sc.SMB_ERR_UNSUPP)
        self.send(0x50, b"\x01", stop=0)
        self.assertEqual(self.bus.i2c_recv(0x50, 3)[0], sc.SMB_ERR_UNSUPP)
        self.assertEqual(self.bus.sim_starts(), 0)
        self.assertEqual(self.lib.smb_i2c_class(sc.SMB_ERR_UNSUPP), sc.I2C_ERROR)

    def test_pending_command_is_tied_to_its_address(self):
        self.send(0x50, b"\x01", stop=0)
        self.assertEqual(self.bus.i2c_recv(0x51, 1)[0], sc.SMB_ERR_UNSUPP)
        self.assertEqual(self.bus.i2c_recv(0x51, 1)[0], sc.SMB_OK)   # stale command dropped

    def test_eeprom_string_written_bytewise_reads_back(self):
        text = b"qnx-smbus"
        for i, b in enumerate(text):
            self.assertEqual(self.send(0x50, bytes([0x60 + i, b])), sc.SMB_OK)
        got = b""
        for i in range(len(text)):
            self.send(0x50, bytes([0x60 + i]), stop=0)
            rc, b = self.bus.i2c_recv(0x50, 1)
            self.assertEqual(rc, sc.SMB_OK)
            got += b
        self.assertEqual(got, text)


if __name__ == "__main__":
    unittest.main()
