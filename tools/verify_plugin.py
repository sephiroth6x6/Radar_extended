"""Check the real DLL metadata used by the POE2Fixer Plugin Manager (Windows x64)."""
import ctypes
import os
import pathlib
import sys


class PluginInfo(ctypes.Structure):
    _fields_ = [
        ("size_bytes", ctypes.c_uint32),
        ("info_version", ctypes.c_uint32),
        ("sdk_version", ctypes.c_int32),
        ("imgui_version_num", ctypes.c_int32),
        ("id", ctypes.c_char_p),
        ("name", ctypes.c_char_p),
        ("version", ctypes.c_char_p),
        ("author", ctypes.c_char_p),
        ("description", ctypes.c_char_p),
    ]


def main():
    if len(sys.argv) != 3:
        raise SystemExit("Usage: verify_plugin.py DLL EXPECTED_VERSION")
    path = pathlib.Path(sys.argv[1]).resolve(strict=True)
    expected = sys.argv[2]
    with os.add_dll_directory(str(path.parent)):
        dll = ctypes.CDLL(str(path))
        get_info = dll.PluginSDK_GetInfo
        get_info.argtypes = []
        get_info.restype = ctypes.POINTER(PluginInfo)
        ptr = get_info()
        if not ptr:
            raise SystemExit("PluginSDK_GetInfo returned NULL")
        info = ptr.contents
        if info.size_bytes < ctypes.sizeof(PluginInfo) or info.info_version != 1:
            raise SystemExit("Unexpected PluginInfo ABI")
        if info.id != b"Radar_extended":
            raise SystemExit(f"Unexpected plugin id: {info.id!r}")
        actual = (info.version or b"").decode("ascii")
        if actual != expected:
            raise SystemExit(f"DLL version {actual!r} does not match release {expected!r}")
        print(f"Verified PluginSDK_GetInfo: Radar_extended {actual}")


if __name__ == "__main__":
    main()
