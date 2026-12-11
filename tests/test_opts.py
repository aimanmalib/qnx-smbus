# SPDX-License-Identifier: Apache-2.0
"""Driver command-line parsing (src/core/smb_opts.c), the options the QNX
DDK passes to init() after it has consumed --u / --b."""
import ctypes
import unittest

from tests import smbcore as sc


class SmbOpts(ctypes.Structure):
    _fields_ = [
        ("port", ctypes.c_uint),
        ("poll_max", ctypes.c_uint),
        ("poll_delay_us", ctypes.c_uint),
        ("busy_retries", ctypes.c_uint),
        ("verbose", ctypes.c_uint),
        ("skip_pci", ctypes.c_int),
        ("pidfile", ctypes.c_char_p),
        ("drop", ctypes.c_int),
        ("uid", ctypes.c_uint),
        ("gid", ctypes.c_uint),
    ]


class OptsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        lib = sc.load()
        lib.smb_opts_defaults.argtypes = [ctypes.POINTER(SmbOpts)]
        lib.smb_opts_defaults.restype = None
        lib.smb_opts_parse.argtypes = [ctypes.POINTER(SmbOpts), ctypes.c_int,
                                       ctypes.POINTER(ctypes.c_char_p), ctypes.c_char_p, ctypes.c_uint]
        lib.smb_opts_parse.restype = ctypes.c_int
        lib.smb_opts_usage.restype = ctypes.c_char_p
        cls.lib = lib

    def parse(self, *args):
        argv_list = [b"smb-piix4"] + [a.encode() for a in args]
        self._keep = (ctypes.c_char_p * len(argv_list))(*argv_list)
        opts = SmbOpts()
        self.lib.smb_opts_defaults(ctypes.byref(opts))
        err = ctypes.create_string_buffer(160)
        rc = self.lib.smb_opts_parse(ctypes.byref(opts), len(argv_list), self._keep, err, len(err))
        return rc, opts, err.value.decode()

    def test_defaults_come_from_config(self):
        rc, o, err = self.parse("-p", "0x700")
        self.assertEqual((rc, err), (sc.SMB_OK, ""))
        self.assertEqual(o.port, 0x700)
        self.assertEqual(o.poll_max, sc.POLL_MAX)
        self.assertEqual((o.verbose, o.skip_pci, o.pidfile), (0, 0, None))

    def test_all_options(self):
        rc, o, _ = self.parse("-p", "1792", "-n", "50", "-d", "0", "-r", "7", "-v", "-v", "-f",
                              "-w", "/tmp/x.pid")
        self.assertEqual(rc, sc.SMB_OK)
        self.assertEqual((o.port, o.poll_max, o.poll_delay_us, o.busy_retries), (0x700, 50, 0, 7))
        self.assertEqual((o.verbose, o.skip_pci, o.pidfile), (2, 1, b"/tmp/x.pid"))

    def test_run_as_user(self):
        rc, o, err = self.parse("-p", "0x700", "-U", "1000:1000")
        self.assertEqual((rc, err), (sc.SMB_OK, ""))
        self.assertEqual((o.drop, o.uid, o.gid), (1, 1000, 1000))
        rc, o, _ = self.parse("-p", "0x700")
        self.assertEqual(o.drop, 0)

    def test_run_as_user_refuses_root_and_bad_forms(self):
        for bad in ("0:0", "1000:0", "0:1000", "1000", ":1000", "1000:", "abc:1", "1:x",
                    "-1:1", "99999999999999999:1", "1000:1000:1"):
            rc, _, err = self.parse("-p", "0x700", "-U", bad)
            self.assertEqual(rc, sc.SMB_ERR_ARG, bad)
            self.assertIn("-U", err)

    def test_port_is_required(self):
        rc, _, err = self.parse("-v")
        self.assertEqual(rc, sc.SMB_ERR_ARG)
        self.assertIn("-p", err)

    def test_bad_ports_rejected(self):
        for bad in ("0", "0x701", "0x10000", "abc", "0x7g0", "-0x700", ""):
            with self.subTest(port=bad):
                rc, _, err = self.parse("-p", bad)
                self.assertEqual(rc, sc.SMB_ERR_ARG)
                self.assertIn("bad port", err)

    def test_out_of_range_poll_values_rejected(self):
        for args in (("-n", "0"), ("-n", "99999999"), ("-r", "0"), ("-d", "10001")):
            with self.subTest(args=args):
                rc, _, _ = self.parse("-p", "0x700", *args)
                self.assertEqual(rc, sc.SMB_ERR_ARG)

    def test_unknown_and_incomplete_options(self):
        for args, word in ((("-x",), "unknown option"), (("--u", "0"), "unknown argument"),
                           (("extra",), "unknown argument"), (("-n",), "needs a value"),
                           (("-w", ""), "empty pid file")):
            with self.subTest(args=args):
                rc, _, err = self.parse("-p", "0x700", *args)
                self.assertEqual(rc, sc.SMB_ERR_ARG)
                self.assertIn(word, err)

    def test_error_buffer_is_bounded(self):
        argv_list = [b"smb-piix4", b"-p", b"0x" + b"7" * 300]
        argv = (ctypes.c_char_p * 3)(*argv_list)
        opts = SmbOpts()
        self.lib.smb_opts_defaults(ctypes.byref(opts))
        err = ctypes.create_string_buffer(b"\xff" * 16, 16)
        self.assertEqual(self.lib.smb_opts_parse(ctypes.byref(opts), 3, argv, err, 8), sc.SMB_ERR_ARG)
        self.assertEqual(err.raw[7], 0)
        self.assertEqual(err.raw[8], 0xff)

    def test_usage_lists_every_option(self):
        usage = self.lib.smb_opts_usage().decode()
        for flag in ("-p", "-n", "-d", "-r", "-f", "-w", "-v"):
            self.assertIn(flag + " ", usage)


if __name__ == "__main__":
    unittest.main()
