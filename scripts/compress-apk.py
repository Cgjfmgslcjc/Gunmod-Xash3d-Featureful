#!/usr/bin/env python3
"""Recompress existing DEFLATED APK entries at a moderate level without changing stored entries."""
from pathlib import Path
import os
import sys
import tempfile
import zipfile

if len(sys.argv) != 2:
    raise SystemExit("Usage: compress-apk.py <apk>")

apk = Path(sys.argv[1])
if not apk.is_file():
    raise SystemExit(f"APK not found: {apk}")

before_size = apk.stat().st_size
fd, temp_name = tempfile.mkstemp(prefix=apk.stem + "-", suffix=".apk", dir=apk.parent)
os.close(fd)
temp = Path(temp_name)

try:
    with zipfile.ZipFile(apk, "r") as source:
        original = [(i.filename, i.CRC, i.file_size, i.compress_type) for i in source.infolist()]
        with zipfile.ZipFile(temp, "w", allowZip64=True) as target:
            target.comment = source.comment
            for info in source.infolist():
                data = source.read(info.filename)
                # Preserve STORED entries (notably native .so libraries) and all
                # other methods. Only DEFLATED entries are recompressed at level 6.
                if info.compress_type == zipfile.ZIP_DEFLATED:
                    target.writestr(info, data, compress_type=info.compress_type, compresslevel=6)
                else:
                    target.writestr(info, data, compress_type=info.compress_type)

    with zipfile.ZipFile(temp, "r") as check:
        rebuilt = [(i.filename, i.CRC, i.file_size, i.compress_type) for i in check.infolist()]
        bad = check.testzip()
        if original != rebuilt or bad is not None:
            raise RuntimeError(f"APK archive verification failed (bad entry: {bad})")

    os.replace(temp, apk)
except Exception:
    temp.unlink(missing_ok=True)
    raise

after_size = apk.stat().st_size
saved = before_size - after_size
percent = (saved * 100.0 / before_size) if before_size else 0.0
print(f"APK recompressed at DEFLATE level 6: {before_size:,} -> {after_size:,} bytes ({saved:+,}, {percent:.1f}%).")
print("Stored entries, including uncompressed native libraries, retain their original compression method.")
