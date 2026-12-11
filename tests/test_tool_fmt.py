# SPDX-License-Identifier: Apache-2.0
"""smbus-tool argument parsing and output formatting (src/core/smbt_fmt.c)."""
import ctypes
import unittest

from tests import smbcore as sc

SKIP, ABSENT, PRESENT, ERROR = 0, 1, 2, 3
SCAN_FIRST, SCAN_LAST = 0x03, 0x77
DUMP_WIDTH = 16


def _sig(lib, name, argtypes, restype=ctypes.c_int):
    fn = getattr(lib, name)
    fn.argtypes = argtypes
    fn.restype = restype


class ToolFmtTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        lib = sc.load()
        u, p = ctypes.c_uint, ctypes.c_char_p
        _sig(lib, "smbt_parse_uint", [p, u, ctypes.POINTER(u)])
        _sig(lib, "smbt_parse_addr", [p, ctypes.POINTER(u)])
        _sig(lib, "smbt_parse_bytes", [ctypes.c_int, ctypes.POINTER(p), ctypes.c_void_p, u])
        _sig(lib, "smbt_format_scan", [ctypes.c_void_p, ctypes.c_size_t, p])
        _sig(lib, "smbt_scan_count", [p], u)
        _sig(lib, "smbt_format_dump_line", [ctypes.c_void_p, ctypes.c_size_t, u, p, u])
        _sig(lib, "smbt_format_bytes", [ctypes.c_void_p, ctypes.c_size_t, p, u])
        cls.lib = lib

    # -- parsing -----------------------------------------------------------
    def parse_uint(self, s, maximum=0xFFFF):
        out = ctypes.c_uint(0xDEAD)
        rc = self.lib.smbt_parse_uint(s.encode(), maximum, ctypes.byref(out))
        return rc, out.value

    def test_parse_uint_bases(self):
        self.assertEqual(self.parse_uint("0x50"), (0, 0x50))
        self.assertEqual(self.parse_uint("80"), (0, 80))
        self.assertEqual(self.parse_uint("0"), (0, 0))

    def test_parse_uint_rejects(self):
        for bad in ("", "-1", "+1", " 1", "0x", "12z", "0x10000", "99999999999999999999"):
            with self.subTest(bad=bad):
                self.assertEqual(self.parse_uint(bad)[0], -1)
        self.assertEqual(self.lib.smbt_parse_uint(None, 1, None), -1)

    def parse_addr(self, s):
        out = ctypes.c_uint(0xDEAD)
        return self.lib.smbt_parse_addr(s.encode(), ctypes.byref(out)), out.value

    def test_parse_addr_range(self):
        self.assertEqual(self.parse_addr("0x50"), (0, 0x50))
        self.assertEqual(self.parse_addr(hex(SCAN_FIRST)), (0, SCAN_FIRST))
        self.assertEqual(self.parse_addr(hex(SCAN_LAST)), (0, SCAN_LAST))
        for reserved in ("0x00", "0x02", "0x78", "0x7f", "0x80"):
            with self.subTest(addr=reserved):
                self.assertEqual(self.parse_addr(reserved)[0], -1)

    def parse_bytes(self, vals, cap=8):
        arr = (ctypes.c_char_p * max(len(vals), 1))(*[v.encode() for v in vals])
        buf = ctypes.create_string_buffer(cap)
        n = self.lib.smbt_parse_bytes(len(vals), arr, buf, cap)
        return n, buf.raw[: max(n, 0)]

    def test_parse_bytes(self):
        self.assertEqual(self.parse_bytes(["0x41", "66", "0xff"]), (3, b"AB\xff"))
        self.assertEqual(self.parse_bytes([]), (0, b""))

    def test_parse_bytes_rejects(self):
        self.assertEqual(self.parse_bytes(["0x100"])[0], -1)
        self.assertEqual(self.parse_bytes(["x"])[0], -1)
        self.assertEqual(self.parse_bytes(["1"] * 3, cap=2)[0], -1)

    # -- scan table ----------------------------------------------------------
    def scan_state(self, present=(), errors=()):
        st = bytearray(128)
        for a in range(SCAN_FIRST, SCAN_LAST + 1):
            st[a] = ABSENT
        for a in present:
            st[a] = PRESENT
        for a in errors:
            st[a] = ERROR
        return bytes(st)

    def format_scan(self, state, cap=1024):
        buf = ctypes.create_string_buffer(cap)
        n = self.lib.smbt_format_scan(buf, cap, state)
        return n, buf.value.decode()

    def test_scan_table_layout(self):
        n, text = self.format_scan(self.scan_state(present=range(0x50, 0x58)))
        self.assertEqual(n, len(text))
        lines = text.splitlines()
        self.assertEqual(len(lines), 9)
        self.assertEqual(lines[0].split(), [f"{c:x}" for c in range(16)])
        self.assertEqual(lines[1], "00:          -- -- -- -- -- -- -- -- -- -- -- -- --")
        self.assertEqual(lines[6], "50: 50 51 52 53 54 55 56 57 -- -- -- -- -- -- -- --")
        self.assertEqual(lines[8], "70: -- -- -- -- -- -- -- --")
        self.assertTrue(all(line == line.rstrip() for line in lines))

    def test_scan_marks_errors(self):
        _, text = self.format_scan(self.scan_state(present=[0x50], errors=[0x30]))
        self.assertIn("30: EE --", text)

    def test_scan_count(self):
        self.assertEqual(self.lib.smbt_scan_count(self.scan_state(present=range(0x50, 0x58))), 8)
        self.assertEqual(self.lib.smbt_scan_count(self.scan_state()), 0)

    def test_scan_small_buffer(self):
        self.assertEqual(self.format_scan(self.scan_state(), cap=40)[0], -1)

    # -- dump / bytes -------------------------------------------------------
    def dump_line(self, offset, data, cap=96):
        buf = ctypes.create_string_buffer(cap)
        n = self.lib.smbt_format_dump_line(buf, cap, offset, data, len(data))
        return n, buf.value.decode()

    def test_dump_line_full(self):
        data = b"qnx-smbus e2e\x00\x01\xff"
        n, text = self.dump_line(0x10, data)
        self.assertEqual(n, len(text))
        self.assertEqual(text, "0x10: 71 6e 78 2d 73 6d 62 75 73 20 65 32 65 00 01 ff  |qnx-smbus e2e...|")

    def test_dump_line_partial_keeps_columns(self):
        _, full = self.dump_line(0, bytes(DUMP_WIDTH))
        _, part = self.dump_line(0, b"AB")
        self.assertEqual(part.index("|"), full.index("|"))
        self.assertTrue(part.endswith("|AB|"))

    def test_dump_line_rejects(self):
        self.assertEqual(self.dump_line(0, b"")[0], -1)
        self.assertEqual(self.dump_line(0, bytes(DUMP_WIDTH + 1))[0], -1)
        self.assertEqual(self.dump_line(0, b"AB", cap=10)[0], -1)

    def test_format_bytes_round_trip(self):
        data = b"\x00A\xff"
        buf = ctypes.create_string_buffer(32)
        n = self.lib.smbt_format_bytes(buf, 32, data, len(data))
        text = buf.value.decode()
        self.assertEqual((n, text), (len(text), "0x00 0x41 0xff"))
        self.assertEqual(self.parse_bytes(text.split()), (3, data))
        self.assertEqual(self.lib.smbt_format_bytes(buf, 6, data, len(data)), -1)


if __name__ == "__main__":
    unittest.main()
