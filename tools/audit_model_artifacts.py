#!/usr/bin/env python3
"""Measure the exact on-disk footprint of downloaded NairoClip model artifacts.

This tool deliberately measures files, not parameter-count estimates. It includes
ONNX external-data files, tokenizers, dictionaries, configs and license payloads
stored below the model root. Incomplete download files are reported as blockers.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
from pathlib import Path
from typing import Any


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def inspect(root: Path, max_bytes: int) -> dict[str, Any]:
    if not root.exists() or not root.is_dir():
        raise ValueError(f"model directory does not exist: {root}")

    records: list[dict[str, Any]] = []
    blockers: list[str] = []
    for path in sorted(root.rglob("*")):
        if path.is_symlink():
            blockers.append(f"symlink is not an auditable artifact: {path.relative_to(root)}")
            continue
        if not path.is_file():
            continue
        relative = path.relative_to(root).as_posix()
        if relative.endswith(".part") or ".part." in relative:
            blockers.append(f"incomplete download: {relative}")
            continue
        size = path.stat().st_size
        if size <= 0:
            blockers.append(f"empty artifact: {relative}")
            continue
        records.append({
            "path": relative,
            "size_bytes": size,
            "sha256": sha256_file(path),
        })

    # Physical storage accounting: two distinct paths count twice even when
    # their hashes match. Shared features should reference one physical file.
    total_bytes = sum(item["size_bytes"] for item in records)
    budget_exceeded = total_bytes > max_bytes
    if budget_exceeded:
        blockers.append(f"model artifact budget exceeded: {total_bytes} > {max_bytes} bytes")
    by_model: dict[str, int] = {}
    for item in records:
        parts = Path(item["path"]).parts
        model_id = parts[0] if len(parts) > 1 else "_unclassified"
        by_model[model_id] = by_model.get(model_id, 0) + item["size_bytes"]

    return {
        "schema_version": 1,
        "root": str(root),
        "complete": not blockers,
        "file_count": len(records),
        "total_bytes": total_bytes,
        "max_bytes": max_bytes,
        "budget_exceeded": budget_exceeded,
        "total_MiB": round(total_bytes / (1024 ** 2), 6),
        "total_GiB": round(total_bytes / (1024 ** 3), 9),
        "by_model_bytes": dict(sorted(by_model.items())),
        "files": records,
        "blockers": blockers,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path("models"))
    parser.add_argument("--max-bytes", type=int, default=18 * 1024 * 1024 * 1024 // 10,
                        help="maximum combined model artifact bytes (default: 1.8 GiB)")
    parser.add_argument("--json", dest="json_path", type=Path)
    args = parser.parse_args()

    try:
        if args.max_bytes <= 0:
            raise ValueError("--max-bytes must be positive")
        report = inspect(args.root, args.max_bytes)
    except (OSError, ValueError) as error:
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
