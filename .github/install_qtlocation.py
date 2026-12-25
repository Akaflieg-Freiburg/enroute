#!/usr/bin/env python3
"""Add Qt Location to a Qt installation made by install-qt-action.

Since Qt 6.12, the Qt online repository keeps Qt Location in a folder of its own, where
aqtinstall (as of December 2026) does not find it. Once aqtinstall supports this, remove
this script and add 'qtlocation' to the modules in the workflows.

Usage: install_qtlocation.py ARCH QT_DIR

ARCH is the architecture as named by aqtinstall, and QT_DIR the directory of the kit, e.g.
"install_qtlocation.py clang_64 $QT_ROOT_DIR". Requires py7zr, which install-qt-action
installs.
"""

import hashlib
import io
import pathlib
import sys
import time
import urllib.request
import xml.etree.ElementTree as ET

import py7zr

SERVER = "https://download.qt.io/online/qtsdkrepository"

# Architecture -> (platform folder, infix in the name of the package folder)
ARCHS = {
    "linux_gcc_64": ("linux_x64/desktop", ""),
    "clang_64": ("mac_x64/desktop", ""),
    "android_arm64_v8a": ("all_os/android", "_arm64_v8a"),
    "ios_device": ("mac_x64/ios", "_device"),
    "ios_simulator_x86_64": ("mac_x64/ios", "_simulator_x86_64"),
}


def download(url):
    for attempt in range(4):
        try:
            with urllib.request.urlopen(url, timeout=60) as reply:
                return reply.read()
        except OSError as error:
            if attempt == 3:
                sys.exit(f"Cannot download {url}: {error}")
            time.sleep(5 * 2**attempt)


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ARCHS:
        sys.exit(f"Usage: {sys.argv[0]} ARCH QT_DIR, where ARCH is one of {', '.join(ARCHS)}")
    arch = sys.argv[1]
    qt_dir = pathlib.Path(sys.argv[2])
    if not (qt_dir / "lib/cmake/Qt6").is_dir():
        sys.exit(f"{qt_dir} is not a Qt installation")

    version = (pathlib.Path(__file__).parent / "qt-version").read_text().strip().replace(".", "")
    platform, infix = ARCHS[arch]
    base = f"{SERVER}/{platform}/qt6_{version}/qt6_{version}{infix}_qtlocation"
    name = f"qt.qt6.{version}.addons.qtlocation.{arch}"

    for package in ET.fromstring(download(f"{base}/Updates.xml")).iter("PackageUpdate"):
        if package.findtext("Name") == name:
            break
    else:
        sys.exit(f"{name} not found in {base}/Updates.xml")

    for archive in package.findtext("DownloadableArchives").split(","):
        url = f"{base}/{name}/{package.findtext('Version')}{archive.strip()}"
        data = download(url)
        if hashlib.sha256(data).hexdigest() != download(f"{url}.sha256").decode().split()[0]:
            sys.exit(f"Wrong checksum: {url}")
        with py7zr.SevenZipFile(io.BytesIO(data)) as file:
            file.extractall(qt_dir)
        print(f"Installed {url}")

    if not (qt_dir / "lib/cmake/Qt6Location").is_dir():
        sys.exit(f"Qt Location is still missing in {qt_dir}")


main()
