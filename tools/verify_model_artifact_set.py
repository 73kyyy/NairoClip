#!/usr/bin/env python3
"""Verify that staged model files exactly match a reviewed artifact manifest.

Unlike the footprint auditor, this checker also proves set completeness: every
manifest artifact must exist with its declared byte count and SHA-256, and no
unlisted payload may be present below the model root.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path, PurePosixPath
from typing import Any

SHA256_RE = re.compile(r"^[0-9a-fA-F]{64}$")
MODEL_ID_RE = re.compile(r"^[a-z0-9][a-z0-9_.-]{1,63}$")


def digest_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def safe_relative_path(value: Any) -> bool:
    if not isinstance(value, str) or not value or "\\" in value:
        return False
    raw_parts = value.split("/")
    path = PurePosixPath(value)
    return (
        not path.is_absolute()
        and path.as_posix() == value
        and all(part not in ("", ".", "..") for part in raw_parts)
        and not (raw_parts and ":" in raw_parts[0])
    )


def verify(manifest_path: Path, root: Path, delivery: str | None = None) -> dict[str, Any]:
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if not isinstance(manifest, dict) or manifest.get("schema_version") != 1:
        raise ValueError("unsupported or malformed manifest")
    manifest_version = manifest.get("manifest_version")
    if not isinstance(manifest_version, str) or not manifest_version.strip():
        raise ValueError("manifest_version must be a non-empty string")
    budget = manifest.get("max_models_bytes")
    artifacts = manifest.get("artifacts")
    if not isinstance(budget, int) or isinstance(budget, bool) or budget <= 0 or budget > 1_395_864_371:
        raise ValueError("max_models_bytes must be an integer in (0, 1395864371]")
    if not isinstance(artifacts, list) or not artifacts:
        raise ValueError("manifest artifacts must be a non-empty array")
    if delivery not in (None, "apk", "download"):
        raise ValueError("delivery must be apk, download, or omitted")
    if any(ancestor.is_symlink() for ancestor in (root, *root.parents)) or not root.is_dir():
        raise ValueError(f"model root and its parent path must not contain symlinks: {root}")

    blockers: list[str] = []
    expected: dict[str, dict[str, Any]] = {}
    declared_total = 0
    download_payload_bytes = 0
    apk_payload_bytes = 0
    for index, artifact in enumerate(artifacts):
        if not isinstance(artifact, dict):
            blockers.append(f"artifact[{index}] is not an object")
            continue
        model_id, rel = artifact.get("model_id"), artifact.get("path")
        size, sha = artifact.get("size_bytes"), artifact.get("sha256")
        artifact_delivery = artifact.get("delivery")
        if artifact_delivery not in ("apk", "download"):
            blockers.append(f"artifact[{index}] has invalid delivery")
            continue
        if delivery is not None and artifact_delivery != delivery:
            continue
        if not isinstance(model_id, str) or not MODEL_ID_RE.fullmatch(model_id):
            blockers.append(f"artifact[{index}] has invalid model_id")
            continue
        if not safe_relative_path(rel):
            blockers.append(f"{model_id}: unsafe artifact path")
            continue
        if not isinstance(size, int) or isinstance(size, bool) or size <= 0:
            blockers.append(f"{model_id}/{rel}: invalid size_bytes")
            continue
        if not isinstance(sha, str) or not SHA256_RE.fullmatch(sha):
            blockers.append(f"{model_id}/{rel}: invalid SHA-256")
            continue
        key = f"{model_id}/{rel}"
        if key in expected:
            blockers.append(f"duplicate manifest artifact path: {key}")
            continue
        expected[key] = {"size_bytes": size, "sha256": sha.lower()}
        declared_total += size
        if artifact_delivery == "download":
            download_payload_bytes += size
        else:
            apk_payload_bytes += size

    if download_payload_bytes > budget:
        blockers.append(f"download payload total exceeds budget: {download_payload_bytes} > {budget}")
    apk_budget = 500 * 1024 * 1024
    if apk_payload_bytes > apk_budget:
        blockers.append(f"APK model payload total exceeds staging budget: {apk_payload_bytes} > {apk_budget}")

    actual: dict[str, Path] = {}
    for path in sorted(root.rglob("*")):
        if path.is_symlink():
            blockers.append(f"symlink is not allowed: {path.relative_to(root).as_posix()}")
            continue
        if path.is_file():
            actual[path.relative_to(root).as_posix()] = path

    expected_paths = set(expected)
    actual_paths = set(actual)
    for missing in sorted(expected_paths - actual_paths):
        blockers.append(f"missing artifact: {missing}")
    for extra in sorted(actual_paths - expected_paths):
        blockers.append(f"unlisted artifact: {extra}")

    verified_bytes = 0
    for key in sorted(expected_paths & actual_paths):
        path = actual[key]
        spec = expected[key]
        size = path.stat().st_size
        if size != spec["size_bytes"]:
            blockers.append(f"size mismatch: {key}: {size} != {spec['size_bytes']}")
            continue
        sha = digest_file(path)
        if sha != spec["sha256"]:
            blockers.append(f"SHA-256 mismatch: {key}")
            continue
        verified_bytes += size

    return {
        "schema_version": 1,
        "delivery_filter": delivery,
        "complete": not blockers,
        "manifest_artifact_count": len(expected),
        "actual_file_count": len(actual),
        "declared_total_bytes": declared_total,
        "download_payload_bytes": download_payload_bytes,
        "apk_payload_bytes": apk_payload_bytes,
        "apk_payload_budget_bytes": 500 * 1024 * 1024,
        "verified_total_bytes": verified_bytes,
        "max_models_bytes": budget,
        "blockers": blockers,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, default=Path("config/ai-models/manifest.json"))
    parser.add_argument("--root", type=Path, default=Path("models"))
    parser.add_argument("--delivery", choices=("apk", "download"), help="verify only one delivery partition")
    parser.add_argument("--json", dest="json_path", type=Path)
    args = parser.parse_args()
    try:
        report = verify(args.manifest, args.root, args.delivery)
    except (OSError, ValueError, json.JSONDecodeError) as error:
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
