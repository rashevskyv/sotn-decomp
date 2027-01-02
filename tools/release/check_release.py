#!/usr/bin/env python3
"""Check the game and Data Maker archives from make_release.sh."""
import argparse
import ipaddress
import os
from io import BytesIO
from pathlib import Path, PurePosixPath
import re
import struct
import sys
import tarfile
import zipfile

PERSONAL_PATH = re.compile(
    rb"(?i)(?:/home/|/Users/|[a-z]:[\\/]+(?:Users|git|Emulators)[\\/]+|/mnt/[a-z]/(?:git|Users|Emulators)/)"
    rb"[a-z0-9_.-]+"
)
PRIVATE_IP = re.compile(
    rb"(?<![\d.])(?:10|192\.168|172\.(?:1[6-9]|2\d|3[01])|169\.254)(?:\.\d{1,3}){2,3}(?![\d.])"
    rb"|(?i:(?<![a-f0-9:])(?:f[cd][a-f0-9]{2}|fe[89ab][a-f0-9]):[a-f0-9:]+)"
)
PRIVATE_NETS = tuple(map(ipaddress.ip_network, (
    "10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "169.254.0.0/16",
    "fc00::/7", "fe80::/10",
)))
DISC_SUFFIXES = {".iso", ".cso", ".cue", ".chd", ".img", ".mdf", ".mds", ".ccd",
                 ".bin", ".pcm", ".at3", ".xa", ".ogg", ".mp3", ".wav", ".flac",
                 ".sav", ".srm", ".mcr", ".mcd", ".ini",
                 ".str", ".mp4", ".webm", ".mkv", ".mov", ".avi"}
SAVE_DIRS = {"bu00", "bu10", "bu01", "bu11", "saves", "voice_manifests"}
# Repository files in spanish.zip: room numbers of the painted map, no game art.
ROOM_SHAPES = {"tools/castlemap/art/map_1.bin", "tools/castlemap/art/map_2.bin"}


def ensure(condition, message):
    if not condition:
        raise ValueError(message)


def inspect_bytes(label, content):
    inspect_strings(label, content)
    # Windows resources and executable string tables often use UTF-16LE.
    for wide in re.finditer(rb"(?:[ -~]\x00){8,}", content):
        inspect_strings(label, wide[0][::2])


def inspect_strings(label, content):
    if label.endswith("/es-python-lib/bin/python3"):
        # CPython freezes this fictional example from ntpath's help in its ELF.
        content = content.replace(
            b"splitroot('C:/Users/Barney') == ('C:', '/', 'Users/Barney')", b""
        )
    if "/es-python-lib/" in label and label.endswith(("/numpy/lib/_datasource.py", "/numpy/lib/utils.py")):
        content = re.sub(rb"/home/(?:guido|alex|user)\b", b"", content)  # NumPy docstring examples
    path = PERSONAL_PATH.search(content)
    ensure(path is None, f"{label}: personal path ({path[0].decode() if path else ''})")
    ip_parser = "/es-python-lib/lib/python" in label and label.endswith("/ipaddress.py")
    for match in PRIVATE_IP.finditer(content):
        try:
            addr = ipaddress.ip_address(match[0].decode())
        except ValueError:
            continue
        if ip_parser and any(addr == net.network_address for net in PRIVATE_NETS):
            continue  # Required standard ranges seeded in Python's IP address parser.
        ensure(not any(addr in net for net in PRIVATE_NETS), f"{label}: LAN address {addr}")

def inspect_zip(archive, label):
    files = set()
    for item in archive.infolist():
        name = item.filename
        safe_name(name)
        ensure((item.external_attr >> 16) & 0o170000 != 0o120000, f"symlink: {name}")
        if not item.is_dir():
            ensure(name not in files, f"duplicate archive member: {name}")
            data = archive.read(item)
            files.add(name)
            inspect_member(f"{label}/{name}", data)
    return files


def inspect_member(label, content):
    if label.endswith(".zip"):
        with zipfile.ZipFile(BytesIO(content)) as nested:
            inspect_zip(nested, label)
    else:
        inspect_bytes(label, content)


def safe_name(name):
    path = PurePosixPath(name)
    ensure(name and not path.is_absolute() and ".." not in path.parts and
           "\\" not in name and ":" not in name,
           f"unsafe archive member: {name}")
    # NumPy build settings, part of the Linux Data Maker's private Python.
    if name in ROOM_SHAPES or (name.endswith(".ini") and "/numpy/core/lib/npy-pkg-config/" in name):
        return
    ensure(path.suffix.lower() not in DISC_SUFFIXES and
           not SAVE_DIRS.intersection(part.lower() for part in path.parts) and
           not path.name.lower().startswith("manifest_voice"),
           f"disc data, settings or save in archive: {name}")


def inspect_tar(archive, label):
    files = set()
    for item in archive:
        name = item.name
        safe_name(name)
        if item.isdir():
            continue
        ensure(name not in files, f"duplicate archive member: {name}")
        if item.islnk():
            # A hardlink carries the bytes of an earlier, already screened member.
            safe_name(item.linkname)
            ensure(item.linkname in files, f"unknown archive hardlink target: {item.linkname}")
        else:
            ensure(item.isfile(), f"unsupported archive member: {name}")
            with archive.extractfile(item) as member:
                inspect_member(f"{label}/{name}", member.read())
        files.add(name)
    return files


def read_member(path, name):
    if path.suffix == ".zip":
        with zipfile.ZipFile(path) as archive:
            return archive.read(name)
    with tarfile.open(path, "r:gz") as archive, archive.extractfile(name) as member:
        return member.read()


def verify_game(path, build, preset, name, version):
    binary = read_member(path, name)
    ensure(b"\0" + version.encode() + b"\0" in binary, f"{path.name}: build version")
    source = (build / preset / "gen/titlemenu/title_menu_gfx.h").read_bytes()
    match = re.search(rb"g_TmPng\[\] = \{([^}]+)\}", source)
    ensure(match, f"{path.name}: title art generation")
    atlas = bytes(map(int, re.findall(rb"\d+", match[1])))
    ensure(atlas.startswith(b"\x89PNG\r\n\x1a\n") and atlas in binary,
           f"{path.name}: embedded title atlas")
    if preset == "win":
        ensure(binary.startswith(b"MZ"), f"{path.name}: Windows PE")
        ico = Path(os.environ["SOTN_ICON"]).read_bytes()
        count = struct.unpack_from("<H", ico, 4)[0]
        ensure(count > 0, "SOTN_ICON: no images")
        for index in range(count):
            size, offset = struct.unpack_from("<II", ico, 6 + index * 16 + 8)
            ensure(size > 0 and offset + size <= len(ico) and ico[offset:offset + size] in binary,
                   f"{path.name}: Windows icon image {index + 1}")
    elif preset == "linux":
        ensure(binary.startswith(b"\x7fELF"), f"{path.name}: Linux ELF")
        ensure(read_member(path, "icon.jpg") == Path(os.environ["SOTN_NRO_ICON"]).read_bytes(),
               f"{path.name}: Linux icon")
    else:
        ensure(binary[0x10:0x14] == b"NRO0", f"{path.name}: NRO header")
        asset = struct.unpack_from("<I", binary, 0x18)[0]
        ensure(binary[asset:asset + 4] == b"ASET", f"{path.name}: NRO assets")
        icon_offset, icon_size, nacp_offset, nacp_size = struct.unpack_from("<QQQQ", binary, asset + 8)
        ensure(binary[asset + icon_offset:asset + icon_offset + icon_size] ==
               Path(os.environ["SOTN_NRO_ICON"]).read_bytes(), f"{path.name}: NRO icon")
        nacp = binary[asset + nacp_offset:asset + nacp_offset + nacp_size]
        ensure(nacp[0x3060:0x3070].split(b"\0")[0] == version.encode(), f"{path.name}: NACP version")


def verify(directory, build, version):
    games = {
        "win64": ("zip", "win", "sotn.exe", {"sotn.exe", "LICENSE"}),
        "linux-x86_64": ("tar.gz", "linux", "sotn", {"sotn", "icon.jpg", "LICENSE"}),
    }
    for platform, preset in (("switch1", "switch"), ("switch2", "switch2")):
        name = f"sotn-reborn-{version}-{platform}.nro"
        games[platform] = ("zip", preset, name, {name, "LICENSE"})

    for platform, (ext, preset, name, required) in games.items():
        path = directory / f"sotn-reborn-{version}-{platform}.{ext}"
        files = inspect_archive(path)
        ensure(files == required | {"THIRD_PARTY.txt"}, f"{path.name}: archive contents")
        ensure(read_member(path, "LICENSE") == Path("LICENSE").read_bytes(), f"{path.name}: project licence")
        verify_game(path, build, preset, name, version)
        print(f"PASS {path.name} | binary, embedded title art, icon, licence and archive contents", flush=True)

    for name in ("sotn-check.nro", "sotn-check-switch2.nro"):
        check = (directory / name).read_bytes()
        inspect_bytes(name, check)
        ensure(check[0x10:0x14] == b"NRO0" and b"\0" + version.encode() + b"\0" in check,
               f"{name}: NRO header or build version")
        print(f"PASS {name} | header, version and paths", flush=True)

    helpers = {"sotn-datamaker", "saturn-assets", "saturn-sfx", "ffmpeg", "sotn-assets", "es-python"}
    required = {"LICENSE", "COPYING.GPLv3", "COPYING.LGPLv2.1", "THIRD_PARTY.txt",
                "DATAMAKER.md", "DATAMAKER.uk.md", "spanish.zip", "licenses_sotn-assets.txt",
                "licenses_sotn-datamaker.txt"}
    for platform, ext in (("win64", "zip"), ("linux-x86_64", "tar.gz")):
        name = f"sotn-reborn-datamaker-{version}-{platform}"
        path = directory / f"{name}.{ext}"
        files = inspect_archive(path)
        if ext == "zip":
            must_have = required | {h + ".exe" for h in helpers} | {
                "libfribidi-0.dll", "licenses/Python.txt", "licenses/pillow.txt",
                "licenses/PyYAML.txt", "licenses/numpy.txt", "licenses/pyinstaller.txt",
            }
        else:
            must_have = required | helpers | {"es-python-lib/bin/python3"}
            ensure(any(file.startswith(name + "/es-python-lib/licenses/") for file in files),
                   f"{path.name}: Linux Python licences")
        expected = {f"{name}/{file}" for file in must_have}
        ensure(expected <= files, f"{path.name}: missing bundle components")
        extra = files - expected
        ensure(not extra or (ext == "tar.gz" and all(
            file.startswith(f"{name}/es-python-lib/") for file in extra
        )), f"{path.name}: unexpected bundle components")
        print(f"PASS {path.name} | helpers, licences and nested archive contents", flush=True)


def inspect_archive(path):
    if path.suffix == ".zip":
        with zipfile.ZipFile(path) as archive:
            return inspect_zip(archive, path.name)
    with tarfile.open(path, "r:gz") as archive:
        return inspect_tar(archive, path.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("build", type=Path)
    parser.add_argument("version")
    args = parser.parse_args()
    try:
        verify(args.directory, args.build, args.version)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile, tarfile.TarError, struct.error) as exc:
        sys.exit(f"Release check: {exc}")
