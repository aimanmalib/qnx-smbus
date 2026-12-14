# SPDX-License-Identifier: Apache-2.0
"""A second device on the bus (docs/decisions/0009): IPMI over SSIF to a BMC
and an EDID display, through the driver's unchanged I2C-to-SMBus mapping."""
import ctypes
import unittest

from tests import smbcore as sc
from tests.base import BusTest

BMC_ADDR, DDC_ADDR = 0x10, 0x58
SSIF_OK, SSIF_ERR_ARG, SSIF_ERR_SHORT, SSIF_ERR_LEN = 0, -1, -2, -3
SSIF_ERR_MISMATCH, SSIF_ERR_IO, SSIF_ERR_BUSY, SSIF_ERR_HEADER, SSIF_ERR_DATA = -4, -5, -6, -7, -8
NETFN_APP, CMD_GET_DEVICE_ID, CMD_GET_SELF_TEST = 0x06, 0x01, 0x04
CC_OK, CC_BUSY, CC_INVALID_CMD, CC_REQ_LEN = 0x00, 0xC0, 0xC1, 0xC7
(DEVICE_ID, DEVICE_REV, FW1, FW2, MFG_ID, PRODUCT_ID, BUSY_READS, BUSY_CC, STRICT_LEN,
 BAD_COUNT) = range(10)
RETRIES = 10  # SSIF_CFG_RETRIES


class Response(ctypes.Structure):
    _fields_ = [("netfn", ctypes.c_uint), ("lun", ctypes.c_uint), ("cmd", ctypes.c_uint),
                ("cc", ctypes.c_uint), ("len", ctypes.c_uint), ("data", ctypes.c_uint8 * 32)]


class Edid(ctypes.Structure):
    _fields_ = [("mfg", ctypes.c_char * 4)] + [
        (n, ctypes.c_uint) for n in ("product", "version", "revision", "week", "year")] + [
        ("serial", ctypes.c_ulong), ("width", ctypes.c_uint), ("height", ctypes.c_uint),
        ("checksum_ok", ctypes.c_int)]


def _bind(lib):
    p, u, v = ctypes.c_void_p, ctypes.c_uint, ctypes.c_void_p
    sigs = {
        "ssif_build_request": ([u, u, u, ctypes.c_char_p, u, p, u], ctypes.c_int),
        "ssif_parse_response": ([ctypes.c_char_p, u, u, p], ctypes.c_int),
        "ssif_transact": ([p, u, u, u, ctypes.c_char_p, u, u, p, ctypes.POINTER(u)], ctypes.c_int),
        "ipmi_decode_device_id": ([p, p], ctypes.c_int),
        "ipmi_format_device_id": ([p, ctypes.c_size_t, p], ctypes.c_int),
        "ssif_format_response": ([p, ctypes.c_size_t, p], ctypes.c_int),
        "edid_decode": ([ctypes.c_char_p, u, p], ctypes.c_int),
        "edid_format": ([p, ctypes.c_size_t, p], ctypes.c_int),
        "bmc_sim_new": ([], v), "bmc_sim_free": ([v], None),
        "bmc_sim_attach": ([v, v, u], ctypes.c_int), "bmc_sim_set": ([v, ctypes.c_int, ctypes.c_ulong], None),
        "bmc_sim_requests": ([v], u), "bmc_sim_last_request": ([v, p, u], u),
        "ddc_sim_new": ([u, u], v), "ddc_sim_free": ([v], None),
        "ddc_sim_attach": ([v, v, u], ctypes.c_int), "ddc_sim_poke": ([v, u, ctypes.c_uint8], None),
        "ssif_sim_io_new": ([p], v), "ssif_sim_io_free": ([v], None), "ssif_sim_io_delays": ([v], u),
    }
    for name, (args, res) in sigs.items():
        fn = getattr(lib, name)
        fn.argtypes, fn.restype = args, res


def text(fn, obj):
    buf = ctypes.create_string_buffer(160)
    n = fn(buf, len(buf), ctypes.byref(obj))
    return n, buf.value.decode()


class SsifMessages(unittest.TestCase):
    """Request building and response parsing, no bus."""

    @classmethod
    def setUpClass(cls):
        cls.lib = sc.load()
        _bind(cls.lib)

    def build(self, netfn, cmd, data=b"", cap=40):
        out = ctypes.create_string_buffer(cap)
        n = self.lib.ssif_build_request(netfn, 0, cmd, data, len(data), out, cap)
        return n, out.raw[: max(n, 0)]

    def test_get_device_id_is_padded_to_a_block_write(self):
        # netfn App (0x06 << 2 = 0x18), cmd 0x01, one pad byte: the driver needs cmd + 3 bytes.
        self.assertEqual(self.build(NETFN_APP, CMD_GET_DEVICE_ID), (4, b"\x02\x18\x01\x00"))

    def test_request_with_data_is_not_padded(self):
        self.assertEqual(self.build(0x0A, 0x43, b"\x00\x00\x00\xff"), (7, b"\x02\x28\x43\x00\x00\x00\xff"))

    def test_bad_requests_are_refused(self):
        self.assertEqual(self.build(0x40, 0x01)[0], SSIF_ERR_ARG)            # netfn has 6 bits
        self.assertEqual(self.build(NETFN_APP, 0x01, bytes(31))[0], SSIF_ERR_ARG)  # > 32 message bytes
        self.assertEqual(self.build(NETFN_APP, 0x01, cap=3)[0], SSIF_ERR_ARG)

    def parse(self, msg, count=None):
        r = Response()
        rc = self.lib.ssif_parse_response(msg, len(msg), len(msg) if count is None else count, ctypes.byref(r))
        return rc, r

    def test_response_fields(self):
        rc, r = self.parse(b"\x1c\x01\x00\x20\x81")
        self.assertEqual(rc, SSIF_OK)
        self.assertEqual((r.netfn, r.lun, r.cmd, r.cc, r.len, bytes(r.data[:2])), (7, 0, 1, 0, 2, b"\x20\x81"))

    def test_response_length_errors_are_named(self):
        self.assertEqual(self.parse(b"\x1c\x01")[0], SSIF_ERR_SHORT)
        self.assertEqual(self.parse(b"\x1c\x01\x00", count=4)[0], SSIF_ERR_LEN)
        self.assertEqual(self.parse(b"\x1c\x01\x00" + bytes(30))[0], SSIF_ERR_LEN)

    def test_device_id_decode_and_text(self):
        data = bytes([0x20, 0x81, 0x01, 0x10, 0x02, 0x00, 0x34, 0x12, 0x00, 0x78, 0x56])
        rc, r = self.parse(b"\x1c\x01\x00" + data)
        self.assertEqual(rc, SSIF_OK)
        ident = ctypes.create_string_buffer(64)
        self.assertEqual(self.lib.ipmi_decode_device_id(ctypes.byref(r), ident), SSIF_OK)
        buf = ctypes.create_string_buffer(160)
        self.assertGreater(self.lib.ipmi_format_device_id(buf, 160, ident), 0)
        self.assertEqual(buf.value.decode(), "device id 0x20, revision 1, firmware 1.10, IPMI 2.0, "
                                             "manufacturer 0x01234, product 0x5678")

    def test_device_id_with_error_code_is_not_decoded(self):
        _, r = self.parse(b"\x1c\x01\xc7")
        self.assertEqual(self.lib.ipmi_decode_device_id(ctypes.byref(r), ctypes.create_string_buffer(64)),
                         SSIF_ERR_DATA)
        self.assertEqual(text(self.lib.ssif_format_response, r)[1],
                         "netfn 0x07 cmd 0x01 cc 0xc7 (request data length invalid):")


class SsifOverTheDriver(BusTest):
    """ssif_transact() through smb_i2c_* and the PIIX4 simulator, as smbus-tool
    does through devctl() on the target."""

    def setUp(self):
        super().setUp()
        _bind(self.lib)
        self.bmc = self.lib.bmc_sim_new()
        self.addCleanup(self.lib.bmc_sim_free, self.bmc)
        for knob, val in ((DEVICE_ID, 0x20), (DEVICE_REV, 1), (FW1, 1), (FW2, 0x10),
                          (MFG_ID, 0x1234), (PRODUCT_ID, 0x5678)):
            self.lib.bmc_sim_set(self.bmc, knob, val)
        self.assertEqual(self.lib.bmc_sim_attach(self.bmc, self.bus.sim, BMC_ADDR), 0)
        self.io = self.lib.ssif_sim_io_new(self.bus.ref)
        self.addCleanup(self.lib.ssif_sim_io_free, self.io)

    def transact(self, cmd=CMD_GET_DEVICE_ID, data=b"", addr=BMC_ADDR, netfn=NETFN_APP, retries=RETRIES):
        r, tries = Response(), ctypes.c_uint(0)
        rc = self.lib.ssif_transact(self.io, addr, netfn, cmd, data, len(data), retries,
                                    ctypes.byref(r), ctypes.byref(tries))
        return rc, r, tries.value

    def test_get_device_id_round_trip(self):
        rc, r, tries = self.transact()
        self.assertEqual((rc, r.netfn, r.cmd, r.cc, tries), (SSIF_OK, NETFN_APP | 1, CMD_GET_DEVICE_ID, CC_OK, 1))
        ident = ctypes.create_string_buffer(64)
        self.assertEqual(self.lib.ipmi_decode_device_id(ctypes.byref(r), ident), SSIF_OK)
        buf = ctypes.create_string_buffer(160)
        self.lib.ipmi_format_device_id(buf, 160, ident)
        self.assertIn("manufacturer 0x01234, product 0x5678", buf.value.decode())
        # The request reached the BMC as one SMBus block write of 3 message bytes.
        req = ctypes.create_string_buffer(32)
        n = self.lib.bmc_sim_last_request(self.bmc, req, 32)
        self.assertEqual(req.raw[:n], b"\x18\x01\x00")
        # The last transaction was a read-byte of the response, not a block read.
        self.assertEqual(self.bus.sim_last_prot(), sc.PROT_BYTE)

    def test_command_with_data(self):
        rc, r, _ = self.transact(cmd=CMD_GET_SELF_TEST)
        self.assertEqual((rc, r.cc, bytes(r.data[: r.len])), (SSIF_OK, CC_OK, b"\x55\x00"))

    def test_error_completion_code_is_returned_not_hidden(self):
        rc, r, _ = self.transact(cmd=0x77)
        self.assertEqual((rc, r.cc), (SSIF_OK, CC_INVALID_CMD))
        self.lib.bmc_sim_set(self.bmc, STRICT_LEN, 1)
        rc, r, _ = self.transact()
        self.assertEqual((rc, r.cc), (SSIF_OK, CC_REQ_LEN))

    def test_busy_bmc_is_retried_a_bounded_number_of_times(self):
        self.lib.bmc_sim_set(self.bmc, BUSY_READS, 3)
        rc, r, tries = self.transact()
        self.assertEqual((rc, r.cc, tries), (SSIF_OK, CC_OK, 4))
        self.assertEqual(self.lib.bmc_sim_requests(self.bmc), 1)     # request sent once
        self.assertEqual(self.lib.ssif_sim_io_delays(self.io), 3)
        self.lib.bmc_sim_set(self.bmc, BUSY_READS, 100)
        rc, _, tries = self.transact(retries=5)
        self.assertEqual((rc, tries), (SSIF_ERR_BUSY, 6))

    def test_node_busy_code_sends_the_request_again(self):
        self.lib.bmc_sim_set(self.bmc, BUSY_CC, 2)
        rc, r, tries = self.transact()
        self.assertEqual((rc, r.cc, tries, self.lib.bmc_sim_requests(self.bmc)), (SSIF_OK, CC_OK, 3, 3))

    def test_wrong_byte_count_is_an_error(self):
        self.lib.bmc_sim_set(self.bmc, BAD_COUNT, 0x40)
        self.assertEqual(self.transact()[0], SSIF_ERR_LEN)

    def test_empty_address_ends_as_busy_after_retries(self):
        rc, _, tries = self.transact(addr=0x11, retries=2)
        self.assertEqual((rc, tries), (SSIF_ERR_BUSY, 3))
        self.assertEqual(self.bus.sim_last_addr() >> 1, 0x11)

    def test_eeproms_still_answer_next_to_the_bmc(self):
        self.bus.sim_poke(0x50, 0x00, 0x92)
        self.assertEqual(self.bus.read_u8("read_byte_data", 0x50, 0x00), (sc.SMB_OK, 0x92))
        self.assertEqual(self.transact()[0], SSIF_OK)


class EdidDisplay(BusTest):
    def setUp(self):
        super().setUp()
        _bind(self.lib)
        self.ddc = self.lib.ddc_sim_new(1280, 800)
        self.addCleanup(self.lib.ddc_sim_free, self.ddc)
        self.assertEqual(self.lib.ddc_sim_attach(self.ddc, self.bus.sim, DDC_ADDR), 0)

    def read_block(self):
        # What `smbus-tool edid` does: read-byte-data at every offset.
        out = bytearray()
        for off in range(128):
            rc, v = self.bus.read_u8("read_byte_data", DDC_ADDR, off)
            self.assertEqual(rc, sc.SMB_OK)
            out.append(v)
        return bytes(out)

    def decode(self, blk):
        info = Edid()
        return self.lib.edid_decode(blk, len(blk), ctypes.byref(info)), info

    def test_edid_header_and_preferred_mode(self):
        blk = self.read_block()
        self.assertEqual(blk[:8], b"\x00\xff\xff\xff\xff\xff\xff\x00")
        rc, info = self.decode(blk)
        self.assertEqual(rc, SSIF_OK)
        self.assertEqual(text(self.lib.edid_format, info)[1],
                         "EDID 1.3, manufacturer SIM, product 0x0b0a, preferred 1280x800, checksum ok")

    def test_bad_header_and_bad_checksum(self):
        self.lib.ddc_sim_poke(self.ddc, 100, 0x42)
        rc, info = self.decode(self.read_block())
        self.assertEqual((rc, info.checksum_ok), (SSIF_OK, 0))
        self.lib.ddc_sim_poke(self.ddc, 0, 0x01)
        self.assertEqual(self.decode(self.read_block())[0], SSIF_ERR_HEADER)
        self.assertEqual(self.decode(b"\x00" * 64)[0], SSIF_ERR_ARG)

    def test_attach_refuses_eeprom_and_taken_addresses(self):
        other = self.lib.ddc_sim_new(640, 480)
        self.addCleanup(self.lib.ddc_sim_free, other)
        self.assertEqual(self.lib.ddc_sim_attach(other, self.bus.sim, 0x50), -1)
        self.assertEqual(self.lib.ddc_sim_attach(other, self.bus.sim, DDC_ADDR), -1)

    def test_nothing_attached_still_nacks(self):
        self.assertEqual(self.bus.read_u8("read_byte_data", 0x59, 0)[0], sc.SMB_ERR_NACK)


if __name__ == "__main__":
    unittest.main()
