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


class SmbHw(ctypes.Structure):
    _fields_ = [("in8", IN8), ("out8", OUT8), ("delay_us", DELAY), ("ctx", ctypes.c_void_p)]


class SmbDev(ctypes.Structure):
    _fields_ = [("hw", ctypes.POINTER(SmbHw)), ("base", ctypes.c_uint)]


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
    return lib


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
