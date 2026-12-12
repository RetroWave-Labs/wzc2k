#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate the Windows 2000 package, including the actual files embedded by NSIS."""

import argparse
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

import pefile

tools = Path(__file__).resolve().parent
allowed = set((tools / "sp4-imports.txt").read_text().splitlines())
release = (tools.parent / "VERSION").read_text().strip()
if (
    not re.fullmatch(r"(?:0|[1-9][0-9]{0,4})(?:\.(?:0|[1-9][0-9]{0,4})){2}", release)
    or max(map(int, release.split("."))) > 65535
):
    raise SystemExit("VERSION must contain three decimal components between 0 and 65535")
numeric = release + ".0"


def check_version(pe, path):
    a, b, c, d = map(int, numeric.split("."))
    ms, ls = a << 16 | b, c << 16 | d
    fixed = getattr(pe, "VS_FIXEDFILEINFO", [])
    if len(fixed) != 1:
        raise SystemExit(f"{path}: missing or ambiguous VERSIONINFO")
    info = fixed[0]
    if (info.FileVersionMS, info.FileVersionLS, info.ProductVersionMS, info.ProductVersionLS) != (ms, ls, ms, ls):
        raise SystemExit(f"{path}: expected file and product version {numeric}")
    if info.FileType != (3 if path.suffix == ".sys" else 1):
        raise SystemExit(f"{path}: incorrect file type")
    for group in pe.FileInfo:
        for resource in group:
            for table in getattr(resource, "StringTable", []):
                if (
                    table.entries.get(b"FileVersion") == numeric.encode()
                    and table.entries.get(b"ProductVersion") == release.encode()
                ):
                    return
    raise SystemExit(f"{path}: incorrect version strings")


def check_image(path, nsis=False):
    with pefile.PE(str(path)) as pe:
        opt = pe.OPTIONAL_HEADER
        expected = 1 if path.suffix == ".sys" else 2 if nsis or path.name == "wzc2ktray.exe" else 3
        subsystem = (opt.MajorSubsystemVersion, opt.MinorSubsystemVersion)
        os_version = (opt.MajorOperatingSystemVersion, opt.MinorOperatingSystemVersion)
        if (
            pe.FILE_HEADER.Machine != 0x14C
            or opt.Magic != 0x10B
            or opt.Subsystem != expected
            or subsystem > (5, 0)
            or os_version > (5, 0)
            or not opt.AddressOfEntryPoint
            or not getattr(pe, "DIRECTORY_ENTRY_IMPORT", [])
            or getattr(pe, "DIRECTORY_ENTRY_DELAY_IMPORT", [])
        ):
            raise SystemExit(f"{path}: invalid PE header for Windows 2000 SP4")
        # NSIS provides prebuilt stubs and DLLs with their own linker settings.
        if not nsis and (
            subsystem != (5, 0)
            or os_version != (5, 0)
            or not opt.DATA_DIRECTORY[5].Size
            or opt.CheckSum != pe.generate_checksum()
            or pe.FILE_HEADER.TimeDateStamp != int(os.environ["SOURCE_DATE_EPOCH"])
        ):
            raise SystemExit(f"{path}: invalid wzc2k build settings")
        if path.suffix.lower() != ".dll":
            check_version(pe, path)
        for module in pe.DIRECTORY_ENTRY_IMPORT:
            for symbol in module.imports:
                name = symbol.name.decode("ascii") if symbol.name else f"#{symbol.ordinal}"
                entry = f"{module.dll.decode('ascii').lower()} {name}"
                if entry not in allowed:
                    raise SystemExit(f"{path}: import outside verified SP4 exports: {entry}")
    print(f"{path.name}: verified x86 PE and SP4 imports")


def check_installer(path, files):
    check_image(path, nsis=True)
    with tempfile.TemporaryDirectory() as tmp:
        dest = Path(tmp)
        extractor = shutil.which("7z") or shutil.which("7zz")
        if not extractor:
            raise SystemExit("Install 7-Zip to verify the NSIS installer")
        subprocess.run([extractor, "x", "-y", f"-o{dest}", str(path)], stdout=subprocess.DEVNULL, check=True)
        for original in files:
            if (dest / original.name).read_bytes() != original.read_bytes():
                raise SystemExit(f"{path}: incorrect payload for {original.name}")
        check_image(dest / "uninstall.exe", nsis=True)
        plugins = list((dest / "$PLUGINSDIR").glob("*.dll"))
        if not {"system.dll", "nsexec.dll", "nsdialogs.dll"} <= {dll.name.lower() for dll in plugins}:
            raise SystemExit(f"{path}: missing installer plug-ins")
        for dll in plugins:
            check_image(dll, nsis=True)
        print(f"{path}: verified {len(files)} package files and installer resources")


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--installer", type=Path)
parser.add_argument("files", nargs="+", type=Path)
args = parser.parse_args()
if args.installer:
    check_installer(args.installer, args.files)
else:
    for image in args.files:
        if image.suffix == ".inf":
            versions = re.findall(rb"^DriverVer=[^,\r\n]+,([^\r\n]+)\r$", image.read_bytes(), re.MULTILINE)
            if versions != [numeric.encode()]:
                raise SystemExit(f"{image}: expected DriverVer {numeric} with CRLF")
        else:
            check_image(image)
