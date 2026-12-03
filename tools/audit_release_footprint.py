#!/usr/bin/env python3
"""Enforce the standalone APK ceiling and combined installed model footprint.

The APK itself must not exceed 500,000,000 bytes. The combined conservative
accounting also adds compressed APK bytes, all uncompressed APK entries, and
separately stored downloaded model files; this intentionally over-counts APK
contents that Android does not extract.
"""
from __future__ import annotations

import argparse
import json
import stat
import sys
import zipfile
from pathlib import Path
from typing import Any

GIB = 1024 ** 3
DEFAULT_LIMIT = 1_800_000_000  # 1.8 GB decimal, total installed app + all models
DEFAULT_APK_LIMIT = 500_000_000  # 500 MB (decimal), per product requirement


def inspect(
    apk: Path,
    models_root: Path,
    max_bytes: int = DEFAULT_LIMIT,
    max_apk_bytes: int = DEFAULT_APK_LIMIT,
) -> dict[str, Any]:
    if max_bytes <= 0:
        raise ValueError("max_bytes must be positive")
    if max_apk_bytes <= 0:
        raise ValueError("max_apk_bytes must be positive")
    if apk.is_symlink() or not apk.is_file():
        raise ValueError(f"APK must be a regular non-symlink file: {apk}")

    apk_compressed_bytes = apk.stat().st_size
    apk_uncompressed_bytes = 0
    blockers: list[str] = []
    if apk_compressed_bytes > max_apk_bytes:
        blockers.append(
            "standalone APK exceeds 500 MB ceiling: "
            f"{apk_compressed_bytes} > {max_apk_bytes} bytes"
        )
    apk_file_count = 0
    with zipfile.ZipFile(apk, "r") as archive:
        bad_member = archive.testzip()
        if bad_member is not None:
            raise ValueError(f"APK ZIP CRC failure: {bad_member}")
        for info in archive.infolist():
            if info.is_dir():
                continue
            mode = (info.external_attr >> 16) & 0xFFFF
            if stat.S_ISLNK(mode):
                raise ValueError(f"APK contains a symlink entry: {info.filename}")
            if info.file_size < 0:
                raise ValueError(f"APK contains an invalid entry size: {info.filename}")
            apk_uncompressed_bytes += info.file_size
            apk_file_count += 1

    model_records: list[dict[str, Any]] = []
    if models_root.exists():
        if models_root.is_symlink() or not models_root.is_dir():
            raise ValueError(f"downloaded model root must be a non-symlink directory: {models_root}")
        for path in sorted(models_root.rglob("*")):
            relative = path.relative_to(models_root).as_posix()
            if path.is_symlink():
                blockers.append(f"symlink in downloaded model tree: {relative}")
                continue
            if not path.is_file():
                continue
            if relative.endswith(".part") or ".part." in relative:
                blockers.append(f"incomplete downloaded model: {relative}")
                continue
            size = path.stat().st_size
            if size <= 0:
                blockers.append(f"empty downloaded model artifact: {relative}")
                continue
            model_records.append({"path": relative, "size_bytes": size})

    downloaded_models_bytes = sum(item["size_bytes"] for item in model_records)
    # Conservative upper bound: APK stored bytes + all uncompressed APK entries
    # (as if all were separately materialized) + downloaded model payloads.
    conservative_installed_bytes = (
        apk_compressed_bytes + apk_uncompressed_bytes + downloaded_models_bytes
    )
    if conservative_installed_bytes > max_bytes:
        blockers.append(
            "combined installed-footprint upper bound exceeds budget: "
            f"{conservative_installed_bytes} > {max_bytes} bytes"
        )

    return {
        "schema_version": 1,
        "complete": not blockers,
        "apk_compressed_bytes": apk_compressed_bytes,
        "max_apk_bytes": max_apk_bytes,
        "apk_size_budget_passed": apk_compressed_bytes <= max_apk_bytes,
        "apk_uncompressed_bytes": apk_uncompressed_bytes,
        "apk_file_count": apk_file_count,
        "downloaded_models_bytes": downloaded_models_bytes,
        "downloaded_model_file_count": len(model_records),
        "conservative_installed_bytes": conservative_installed_bytes,
        "max_bytes": max_bytes,
        "conservative_installed_MiB": round(conservative_installed_bytes / (1024 ** 2), 6),
        "conservative_installed_GiB": round(conservative_installed_bytes / GIB, 9),
        "downloaded_models": model_records,
        "blockers": blockers,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apk", type=Path, required=True)
    parser.add_argument("--models-root", type=Path, default=Path("models"))
    parser.add_argument("--max-bytes", type=int, default=DEFAULT_LIMIT)
    parser.add_argument("--max-apk-bytes", type=int, default=DEFAULT_APK_LIMIT)
    parser.add_argument("--json", dest="json_path", type=Path)
    args = parser.parse_args()
    try:
        report = inspect(args.apk, args.models_root, args.max_bytes, args.max_apk_bytes)
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 2
    rendered = json.dumps(report, ensure_ascii=False, indent=2) + "\n"
    if args.json_path:
        args.json_path.parent.mkdir(parents=True, exist_ok=True)
        args.json_path.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0 if report["complete"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
