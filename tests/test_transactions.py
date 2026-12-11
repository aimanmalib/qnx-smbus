# SPDX-License-Identifier: Apache-2.0
"""Every SMBus transaction type against the simulated EEPROMs at 0x50-0x57."""
import ctypes
import unittest

from tests import smbcore as sc
from tests.base import BusTest


class Transactions(BusTest):
    def test_layout_matches_c(self):
        self.assertEqual(self.lib.smb_dev_sizeof(), ctypes.sizeof(sc.SmbDev))

    def test_quick_finds_all_eight_eeproms(self):
        found = [a for a in range(0x03, 0x78) if self.bus.quick(a, 0) == sc.SMB_OK]
        self.assertEqual(found, list(range(0x50, 0x58)))
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_QUICK)

    def test_fresh_eeprom_reads_zero(self):
        for addr in range(0x50, 0x58):
            self.assertEqual(self.bus.read_u8("read_byte_data", addr, 0), (sc.SMB_OK, 0))

    def test_write_then_read_byte_data(self):
        self.assertEqual(self.bus.write_byte_data(0x50, 0x10, 0xA5), sc.SMB_OK)
        self.assertEqual(self.bus.sim_peek(0x50, 0x10), 0xA5)
        self.assertEqual(self.bus.read_u8("read_byte_data", 0x50, 0x10), (sc.SMB_OK, 0xA5))
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BYTE_DATA)
        self.assertEqual(self.bus.sim_last_addr(), (0x50 << 1) | 1)

    def test_write_byte_sets_pointer_for_read_byte(self):
        for i, b in enumerate(b"QNX"):
            self.bus.sim_poke(0x53, 0x20 + i, b)
        self.assertEqual(self.bus.write_byte(0x53, 0x20), sc.SMB_OK)
        got = bytes(self.bus.read_u8("read_byte", 0x53)[1] for _ in range(3))
        self.assertEqual(got, b"QNX")
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BYTE)

    def test_word_data_is_little_endian(self):
        self.assertEqual(self.bus.write_word_data(0x51, 0x40, 0xBEEF), sc.SMB_OK)
        self.assertEqual(self.bus.sim_peek(0x51, 0x40), 0xEF)
        self.assertEqual(self.bus.sim_peek(0x51, 0x41), 0xBE)
        out = ctypes.c_uint16(0)
        self.assertEqual(self.bus.read_word_data(0x51, 0x40, ctypes.byref(out)), sc.SMB_OK)
        self.assertEqual(out.value, 0xBEEF)

    def test_block_write_puts_count_then_data_on_the_wire(self):
        data = bytes(range(1, 33))
        self.assertEqual(self.bus.block_write(0x52, 0x00, data, len(data)), sc.SMB_OK)
        self.assertEqual(self.bus.sim_peek(0x52, 0x00), 32)
        self.assertEqual(bytes(self.bus.sim_peek(0x52, i) for i in range(1, 33)), data)

    def test_block_read_round_trip(self):
        self.assertEqual(self.bus.block_write(0x52, 0x80, b"hello", 5), sc.SMB_OK)
        self.assertEqual(self.bus.block_read(0x52, 0x80), (sc.SMB_OK, b"hello"))
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BLOCK)

    def test_block_over_32_bytes_is_refused_without_bus_traffic(self):
        self.assertEqual(self.bus.block_write(0x50, 0, bytes(33), 33), sc.SMB_ERR_ARG)
        self.assertEqual(self.bus.block_write(0x50, 0, b"", 0), sc.SMB_ERR_ARG)
        self.assertEqual(self.bus.sim_starts(), 0)

    def test_address_above_7_bits_is_refused(self):
        self.assertEqual(self.bus.quick(0x80, 0), sc.SMB_ERR_ARG)
        self.assertEqual(self.bus.sim_starts(), 0)

    def test_polling_waits_for_completion(self):
        self.bus.sim_set_latency(50)
        self.assertEqual(self.bus.write_byte_data(0x57, 0xFF, 0x42), sc.SMB_OK)
        self.assertEqual(self.bus.read_u8("read_byte_data", 0x57, 0xFF), (sc.SMB_OK, 0x42))

    def test_status_is_clear_after_each_transaction(self):
        self.bus.read_u8("read_byte_data", 0x50, 0)
        self.bus.quick(0x30, 0)
        self.assertEqual(self.bus.sim_reg(0) & 0x1F, 0)


if __name__ == "__main__":
    unittest.main()
