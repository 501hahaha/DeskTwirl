# SPDX-FileCopyrightText: 2027 DeskTwirl contributors
# SPDX-License-Identifier: MIT
"""Collect notices from the corresponding source archives without unpacking them."""
import argparse
import hashlib
from pathlib import Path
import re
import tarfile

SOURCES = {
    "qtbase-everywhere-src-6.9.0.tar.xz": "c1800c2ea835801af04a05d4a32321d79a93954ee3ae2172bbeacf13d1f0598c",
    "qtsvg-everywhere-src-6.9.0.tar.xz": "ec359d930c95935ea48af58b100c2f5d0d275968ec8ca1e0e76629b7159215fc",
    "openssl-3.5.10.tar.gz": "809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03",
}

INTRO = """DeskTwirl for Windows
Project and corresponding source packages: https://github.com/501hahaha/DeskTwirl/releases
See LICENSE, LICENSES and NOTICE.md for the application and artwork.
Qt Base and Qt SVG 6.9.0, Copyright The Qt Company Ltd. and other contributors.
The Qt libraries and plugins in this package use the GPL version 2 option.
See https://www.qt.io/licensing/ and https://doc.qt.io/qt-6/licensing.html
OpenSSL 3.5.10 is included under Apache License 2.0. See OpenSSL-LICENSE.txt
and LICENSE_EXCEPTION. This product includes software developed by the
OpenSSL Project for use in the OpenSSL Toolkit (https://www.openssl.org/).
CLI11 2.4.2 and toml++ 3.4.0 are compiled into the application.
The Windows SDK, Visual C++ runtime and .NET Framework are not redistributed.
The following notices also cover optional components in the Qt source
distribution that may not be present in this binary package.
"""

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("sources", type=Path)
    parser.add_argument("include", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    parts = [INTRO]
    for name, limit in (("CLI/CLI.hpp", 33), ("toml++/toml.h", 45)):
        header = (args.include / name).read_text(encoding="utf-8-sig")
        parts.append("\n".join(header.splitlines()[:limit]))
    seen = set()
    for name, expected in SOURCES.items():
        path = args.sources / name
        if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError("Unexpected archive " + name)
        parts.append(name + "  SHA-256 " + expected)
        with tarfile.open(path, mode="r|*") as archive:
            for entry in archive:
                rel = entry.name.partition("/")[2]
                if not entry.isfile() or entry.size > 2_000_000:
                    continue
                if rel.startswith("src/") and re.search(
                    r"/(license[^/]*|copying[^/]*|notice[^/]*|copyright[^/]*|.*licen[cs]e\.txt|FTL.TXT|README.ijg|qt_attribution.*\.json)$", rel, re.I
                ):
                    if rel.endswith((".png", ".jpg", ".in")):
                        continue
                elif not (rel.startswith("LICENSES/") and rel.endswith(".txt") or rel in {"LICENSE.txt","NOTICE","AUTHORS.md"}):
                    continue
                raw = archive.extractfile(entry).read()
                if raw in seen or b"\0" in raw:
                    continue
                seen.add(raw)
                try:
                    text = raw.decode("utf-8-sig")
                except UnicodeDecodeError:
                    text = raw.decode("latin1")
                parts.extend(["==== " + entry.name + " ====", text])
    args.output.write_text("\n\n".join(parts), encoding="utf-8")

if __name__ == "__main__":
    main()
