# SPDX-License-Identifier: Apache-2.0
"""ctypes bindings for build/host/libsmbcore.so (built by `make test-lib`)."""
import ctypes
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
LIB_PATH = ROOT / "build" / "host" / "libsmbcore.so"

IN8 = ctypes.CFUNCTYPE(ctypes.c_uint8, ctypes.c_void_p, ctypes.c_uint)
OUT8 = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint8)
DELAY = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_uint)

SMB_OK = 0
SMB_ERR_NACK = -1
SMB_ERR_BUS = -2
SMB_ERR_FAILED = -3
SMB_ERR_TIMEOUT = -4
SMB_ERR_BUSY = -5
SMB_ERR_ARG = -6
SMB_ERR_NODEV = -7
SMB_ERR_PROTO = -8
SMB_ERR_UNSUPP = -9
SMB_STATUS_MIN = SMB_ERR_UNSUPP

# Values from src/core/config.h and piix4_regs.h used by the tests.
BLOCK_MAX = 32
POLL_MAX = 10000
PROT_QUICK, PROT_BYTE, PROT_BYTE_DATA, PROT_WORD_DATA, PROT_BLOCK = 0, 1, 2, 3, 5
I2C_DONE, I2C_NACK, I2C_ARBL, I2C_ERROR = 0, 1, 2, 3

# Simulator faults (tests/sim/piix4_sim.h).
SIM_OK, SIM_STUCK_BUSY, SIM_HANG, SIM_BUS_ERR, SIM_FAILED, SIM_BAD_BLOCK = range(6)


class SmbHw(ctypes.Structure):
    _fields_ = [("in8", IN8), ("out8", OUT8), ("delay_us", DELAY), ("ctx", ctypes.c_void_p)]


class SmbDev(ctypes.Structure):
    _fields_ = [
        ("hw", ctypes.POINTER(SmbHw)),
        ("base", ctypes.c_uint),
        ("poll_max", ctypes.c_uint),
        ("poll_delay_us", ctypes.c_uint),
        ("busy_retries", ctypes.c_uint),
        ("pending_cmd", ctypes.c_int),
        ("pending_addr", ctypes.c_uint),
    ]


def load():
    if not LIB_PATH.exists():
        raise FileNotFoundError(f"{LIB_PATH} missing: run `make test-lib` first")
    lib = ctypes.CDLL(str(LIB_PATH))
    lib.smb_bind.argtypes = [ctypes.POINTER(SmbDev), ctypes.POINTER(SmbHw), ctypes.c_uint]
    lib.smb_bind.restype = ctypes.c_int
    lib.smb_probe.argtypes = [ctypes.POINTER(SmbDev)]
    lib.smb_probe.restype = ctypes.c_int
    lib.smb_strerror.argtypes = [ctypes.c_int]
    lib.smb_strerror.restype = ctypes.c_char_p
    _sig(lib, "smb_dev_sizeof", [], ctypes.c_size_t)
    dev = ctypes.POINTER(SmbDev)
    u, u8, buf = ctypes.c_uint, ctypes.c_uint8, ctypes.c_char_p
    _sig(lib, "smb_bus_reset", [dev])
    _sig(lib, "smb_quick", [dev, u, ctypes.c_int])
    _sig(lib, "smb_read_byte", [dev, u, ctypes.POINTER(u8)])
    _sig(lib, "smb_write_byte", [dev, u, u8])
    _sig(lib, "smb_read_byte_data", [dev, u, u8, ctypes.POINTER(u8)])
    _sig(lib, "smb_write_byte_data", [dev, u, u8, u8])
    _sig(lib, "smb_read_word_data", [dev, u, u8, ctypes.POINTER(ctypes.c_uint16)])
    _sig(lib, "smb_write_word_data", [dev, u, u8, ctypes.c_uint16])
    _sig(lib, "smb_block_read", [dev, u, u8, ctypes.c_void_p, ctypes.POINTER(u)])
    _sig(lib, "smb_block_write", [dev, u, u8, buf, u])
    _sig(lib, "smb_i2c_send", [dev, u, buf, u, ctypes.c_int])
    _sig(lib, "smb_i2c_recv", [dev, u, ctypes.c_void_p, u, ctypes.c_int])
    _sig(lib, "smb_i2c_xfer", [dev, u, buf, u, ctypes.c_void_p, u])
    _sig(lib, "smb_i2c_class", [ctypes.c_int])
    sim = ctypes.c_void_p
    _sig(lib, "piix4_sim_new", [u], sim)
    _sig(lib, "piix4_sim_free", [sim], None)
    _sig(lib, "piix4_sim_hw", [sim], ctypes.POINTER(SmbHw))
    _sig(lib, "piix4_sim_set_fault", [sim, ctypes.c_int], None)
    _sig(lib, "piix4_sim_set_latency", [sim, u], None)
    _sig(lib, "piix4_sim_peek", [sim, u, u], u8)
    _sig(lib, "piix4_sim_poke", [sim, u, u, u8], None)
    for name in ("kills", "starts", "status_reads", "last_prot", "last_addr"):
        _sig(lib, "piix4_sim_" + name, [sim], u)
    _sig(lib, "piix4_sim_reg", [sim, u], u8)
    return lib


def _sig(lib, name, argtypes, restype=ctypes.c_int):
    fn = getattr(lib, name)
    fn.argtypes = argtypes
    fn.restype = restype


class Bus:
    """A simulated PIIX4 at `base` plus a bound core handle."""

    def __init__(self, lib, base=0x700):
        self.lib = lib
        self.sim = lib.piix4_sim_new(base)
        self.dev = SmbDev()
        rc = lib.smb_bind(ctypes.byref(self.dev), lib.piix4_sim_hw(self.sim), base)
        if rc != SMB_OK:
            raise RuntimeError(f"smb_bind failed: {rc}")
        self.ref = ctypes.byref(self.dev)

    def close(self):
        if self.sim:
            self.lib.piix4_sim_free(self.sim)
            self.sim = None

    def __getattr__(self, name):
        """bus.read_byte_data(...) -> lib.smb_read_byte_data(dev, ...);
        bus.sim_kills() -> lib.piix4_sim_kills(sim)."""
        if name.startswith("sim_"):
            fn = getattr(self.lib, "piix4_" + name)
            return lambda *a: fn(self.sim, *a)
        fn = getattr(self.lib, "smb_" + name)
        return lambda *a: fn(self.ref, *a)

    def read_u8(self, fn, *args):
        out = ctypes.c_uint8(0xEE)
        rc = getattr(self, fn)(*args, ctypes.byref(out))
        return rc, out.value

    def i2c_recv(self, addr, n, stop=1):
        out = ctypes.create_string_buffer(max(n, 1))
        rc = self.lib.smb_i2c_recv(self.ref, addr, out, n, stop)
        return rc, out.raw[:n]

    def i2c_xfer(self, addr, data, n):
        out = ctypes.create_string_buffer(max(n, 1))
        rc = self.lib.smb_i2c_xfer(self.ref, addr, data, len(data), out, n)
        return rc, out.raw[:n]

    def block_read(self, addr, cmd):
        out = ctypes.create_string_buffer(BLOCK_MAX)
        n = ctypes.c_uint(0xEE)
        rc = self.lib.smb_block_read(self.ref, addr, cmd, out, ctypes.byref(n))
        return rc, out.raw[: n.value]


class PortSpace:
    """Python-side port I/O used by the S0 tests: a flat 16-bit port map.
    Keeps references to the ctypes callbacks so they are not collected."""

    def __init__(self, fill=0x00):
        self.ports = {}
        self.fill = fill
        self.writes = []
        self._in8 = IN8(lambda _ctx, port: self.ports.get(port, self.fill))
        self._out8 = OUT8(self._write)
        self._delay = DELAY(lambda _ctx, _us: None)
        self.hw = SmbHw(self._in8, self._out8, self._delay, None)

    def _write(self, _ctx, port, value):
        self.writes.append((port, value))
        self.ports[port] = value
