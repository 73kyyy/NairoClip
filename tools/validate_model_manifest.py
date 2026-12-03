#!/usr/bin/env python3
"""Fail-closed preflight validation for a signed NairoClip model manifest.

This runs before any model download. It intentionally uses only the Python
standard library so the admission gate does not depend on an optional package.
The detached signature is verified separately by fetch_models.sh.
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path, PurePosixPath
from typing import Any
from urllib.parse import urlparse

MAX_MODEL_BYTES = 1_800_000_000  # 1.8 GB decimal
SHA256_RE = re.compile(r"^[0-9a-fA-F]{64}$")
REVISION_RE = re.compile(r"^[0-9a-fA-F]{7,64}$")
MODEL_ID_RE = re.compile(r"^[a-z0-9][a-z0-9_.-]{1,63}$")
MODEL_LICENSES = ("Apache-2.0", "MIT", "BSD-2-Clause", "BSD-3-Clause", "ISC", "Zlib", "CC-BY-4.0")
DATA_LICENSES = ("CC0-1.0", "CC-BY-3.0", "CC-BY-4.0", "Apache-2.0", "MIT", "BSD-2-Clause", "BSD-3-Clause", "ISC", "Zlib")
PLATFORMS = {"android-arm64", "ios-arm64", "windows-x64", "macos-arm64", "macos-x64", "linux-x64"}


def https(value: Any) -> bool:
    if not isinstance(value, str) or not value or any(ch.isspace() or ord(ch) < 0x20 for ch in value):
        return False
    try:
        parsed = urlparse(value)
        # Require a real HTTPS authority; reject credential-bearing URLs and
        # malformed/out-of-range ports instead of accepting netloc alone.
        hostname = parsed.hostname
        port = parsed.port
    except ValueError:
        return False
    return (
        parsed.scheme == "https"
        and bool(hostname)
        and parsed.username is None
        and parsed.password is None
        and (port is None or 1 <= port <= 65535)
    )


def nonempty(value: Any) -> bool:
    return isinstance(value, str) and bool(value.strip())


def safe_path(value: Any) -> bool:
    if not isinstance(value, str) or not value or "\\" in value:
        return False
    parts = value.split("/")
    path = PurePosixPath(value)
    return (
        not path.is_absolute()
        and path.as_posix() == value
        and all(part not in ("", ".", "..") for part in parts)
        and ":" not in parts[0]
    )


def validate(manifest: Any) -> list[str]:
    errors: list[str] = []
    if not isinstance(manifest, dict):
        return ["manifest root must be an object"]
    allowed_root = {"schema_version", "manifest_version", "max_models_bytes", "artifacts"}
    if set(manifest) - allowed_root:
        errors.append("manifest contains unknown top-level properties")
    if manifest.get("schema_version") != 2:
        errors.append("schema_version must equal 2")
    if not nonempty(manifest.get("manifest_version")):
        errors.append("manifest_version must be a non-empty string")
    budget = manifest.get("max_models_bytes")
    if not isinstance(budget, int) or isinstance(budget, bool) or not 0 < budget <= MAX_MODEL_BYTES:
        errors.append(f"max_models_bytes must be an integer in (0, {MAX_MODEL_BYTES}]")
        budget = 0
    artifacts = manifest.get("artifacts")
    if not isinstance(artifacts, list) or not artifacts:
        errors.append("artifacts must be a non-empty array")
        return errors

    seen: set[tuple[str, str]] = set()
    gguf_roles: dict[str, list[str]] = {}
    total = 0
    for index, item in enumerate(artifacts):
        prefix = f"artifact[{index}]"
        if not isinstance(item, dict):
            errors.append(f"{prefix} must be an object")
            continue
        allowed_artifact = {"model_id", "version", "upstream_revision", "upstream_repo_url", "model_card_url", "path", "url", "size_bytes", "sha256", "format", "artifact_role", "runtime_revision", "source_model_revision", "precision", "storage_precision", "license", "license_url", "attribution_text", "runtime_version", "opset", "input_signature", "output_signature", "platforms", "delivery", "depends_on", "commercial_use_approved", "weight_redistribution_approved", "training_data_rights"}
        if set(item) - allowed_artifact:
            errors.append(f"{prefix} contains unknown properties")
        required_artifact = allowed_artifact - {"format", "artifact_role", "runtime_revision", "source_model_revision", "storage_precision", "depends_on", "opset", "input_signature", "output_signature"}
        if required_artifact - set(item):
            errors.append(f"{prefix} is missing required properties: {sorted(required_artifact - set(item))}")
        if "depends_on" in item and (not isinstance(item["depends_on"], list) or any(not isinstance(dep, str) or not dep for dep in item["depends_on"])):
            errors.append(f"{prefix} depends_on must be an array of non-empty strings")
        model_id, path = item.get("model_id"), item.get("path")
        if not isinstance(model_id, str) or not MODEL_ID_RE.fullmatch(model_id):
            errors.append(f"{prefix} has invalid model_id")
            model_id = f"invalid-{index}"
        if not safe_path(path):
            errors.append(f"{prefix} has unsafe or non-canonical path")
            path = f"invalid-{index}"
        key = (model_id, path)
        if key in seen:
            errors.append(f"{prefix} duplicates model_id/path")
        seen.add(key)

        if not nonempty(item.get("version")):
            errors.append(f"{prefix} version is missing")
        if not isinstance(item.get("upstream_revision"), str) or not REVISION_RE.fullmatch(item["upstream_revision"]):
            errors.append(f"{prefix} upstream_revision must be an immutable hexadecimal revision")
        if not https(item.get("upstream_repo_url")):
            errors.append(f"{prefix} upstream_repo_url must be HTTPS")
        if not https(item.get("model_card_url")):
            errors.append(f"{prefix} model_card_url must be HTTPS")
        if not https(item.get("url")):
            errors.append(f"{prefix} url must be HTTPS")
        size = item.get("size_bytes")
        if not isinstance(size, int) or isinstance(size, bool) or size <= 0:
            errors.append(f"{prefix} size_bytes must be a positive integer")
        else:
            total += size
        if not isinstance(item.get("sha256"), str) or not SHA256_RE.fullmatch(item["sha256"]):
            errors.append(f"{prefix} sha256 must be 64 hexadecimal characters")
        artifact_format = item.get("format", "onnx")
        if artifact_format not in ("onnx", "gguf"):
            errors.append(f"{prefix} format must be onnx or gguf")
        if artifact_format == "onnx":
            if item.get("precision") != "fp16":
                errors.append(f"{prefix} ONNX precision must declare FP16 graph computation")
            opset = item.get("opset")
            if not isinstance(opset, int) or isinstance(opset, bool) or opset <= 0:
                errors.append(f"{prefix} ONNX opset must be a positive integer")
            for field in ("input_signature", "output_signature"):
                signature = item.get(field)
                if not isinstance(signature, list) or not signature:
                    errors.append(f"{prefix} {field} must be a non-empty array for ONNX")
                else:
                    names: set[str] = set()
                    for tensor_index, tensor in enumerate(signature):
                        tp = f"{prefix} {field}[{tensor_index}]"
                        if not isinstance(tensor, dict) or set(tensor) != {"name", "dtype", "shape"}:
                            errors.append(f"{tp} must contain only name, dtype and shape")
                            continue
                        if not nonempty(tensor.get("name")) or not nonempty(tensor.get("dtype")):
                            errors.append(f"{tp} name and dtype are required")
                        elif tensor["name"] in names:
                            errors.append(f"{tp} duplicates a tensor name")
                        else:
                            names.add(tensor["name"])
                        shape = tensor.get("shape")
                        if not isinstance(shape, list) or not shape:
                            errors.append(f"{tp} shape must be a non-empty array")
                        elif any(dim is not None and (not isinstance(dim, int) or isinstance(dim, bool) or dim <= 0) for dim in shape):
                            errors.append(f"{tp} shape dimensions must be positive integers or null for dynamic dimensions")
            if "artifact_role" in item or "runtime_revision" in item or "source_model_revision" in item:
                errors.append(f"{prefix} artifact_role/runtime_revision/source_model_revision are only valid for GGUF artifacts")
        else:
            if item.get("precision") != "q8_0":
                errors.append(f"{prefix} GGUF precision must be q8_0")
            role = item.get("artifact_role")
            if role not in ("weights", "audio_projector", "auxiliary"):
                errors.append(f"{prefix} GGUF artifact_role must identify weights/audio_projector/auxiliary")
            else:
                gguf_roles.setdefault(model_id, []).append(role)
            if any(field in item for field in ("opset", "input_signature", "output_signature")):
                errors.append(f"{prefix} GGUF artifacts must not declare ONNX opset/tensor signatures")
            if not isinstance(item.get("runtime_version"), str) or not item["runtime_version"].startswith("llama.cpp-"):
                errors.append(f"{prefix} GGUF runtime_version must pin llama.cpp")
            if not isinstance(item.get("runtime_revision"), str) or not REVISION_RE.fullmatch(item["runtime_revision"]):
                errors.append(f"{prefix} GGUF runtime_revision must be an immutable llama.cpp commit")
            if not isinstance(item.get("source_model_revision"), str) or not REVISION_RE.fullmatch(item["source_model_revision"]):
                errors.append(f"{prefix} GGUF source_model_revision must pin the original model")
        storage_precision = item.get("storage_precision", "fp16" if artifact_format == "onnx" else None)
        if artifact_format == "onnx" and storage_precision not in ("fp16", "fp32"):
            errors.append(f"{prefix} ONNX storage_precision must be fp16 or fp32")
        if artifact_format == "gguf" and storage_precision != "q8_0":
            errors.append(f"{prefix} GGUF storage_precision must be q8_0")
        if item.get("license") not in MODEL_LICENSES:
            errors.append(f"{prefix} model-weight license is not on the commercial-use allowlist")
        if not https(item.get("license_url")):
            errors.append(f"{prefix} license_url must be HTTPS")
        if not nonempty(item.get("attribution_text")):
            errors.append(f"{prefix} model attribution_text is required")
        if not nonempty(item.get("runtime_version")):
            errors.append(f"{prefix} runtime_version is required")
        platforms = item.get("platforms")
        if not isinstance(platforms, list) or any(not isinstance(p, str) or p not in PLATFORMS for p in platforms) or len(platforms) != len(set(platforms)):
            errors.append(f"{prefix} platforms contains invalid or duplicate values")
        elif not {"android-arm64", "ios-arm64"}.issubset(platforms):
            errors.append(f"{prefix} must target both Android arm64 and iOS arm64")
        if item.get("delivery") not in ("apk", "download"):
            errors.append(f"{prefix} delivery must be apk or download")
        if item.get("commercial_use_approved") is not True:
            errors.append(f"{prefix} commercial use is not explicitly approved")
        if item.get("weight_redistribution_approved") is not True:
            errors.append(f"{prefix} weight redistribution is not explicitly approved")

        rights = item.get("training_data_rights")
        if not isinstance(rights, dict):
            errors.append(f"{prefix} training_data_rights is missing")
            continue
        allowed_rights = {"status", "commercial_training_approved", "derived_weights_distribution_approved", "datasets", "evidence_urls", "third_party_assets_reviewed"}
        if set(rights) != allowed_rights:
            errors.append(f"{prefix} training_data_rights has missing or unknown properties")
        if rights.get("status") != "approved" or rights.get("commercial_training_approved") is not True or rights.get("derived_weights_distribution_approved") is not True or rights.get("third_party_assets_reviewed") is not True:
            errors.append(f"{prefix} training-data, derived-weight or third-party-asset rights are not fully approved")
        datasets = rights.get("datasets")
        if not isinstance(datasets, list) or not datasets:
            errors.append(f"{prefix} training_data_rights.datasets must be non-empty")
        else:
            for di, dataset in enumerate(datasets):
                dp = f"{prefix} dataset[{di}]"
                if not isinstance(dataset, dict):
                    errors.append(f"{dp} must be an object")
                    continue
                allowed_dataset = {"name", "version", "license", "license_url", "commercial_use", "derived_weights_allowed", "source_url", "attribution_text", "content_manifest_sha256", "content_manifest_url"}
                if set(dataset) != allowed_dataset:
                    errors.append(f"{dp} has missing or unknown properties")
                for field in ("name", "version", "attribution_text"):
                    if not nonempty(dataset.get(field)):
                        errors.append(f"{dp} {field} is required")
                if dataset.get("license") not in DATA_LICENSES:
                    errors.append(f"{dp} license is not on the commercial-use allowlist")
                if not https(dataset.get("license_url")) or not https(dataset.get("source_url")):
                    errors.append(f"{dp} source_url and license_url must be HTTPS")
                if not isinstance(dataset.get("content_manifest_sha256"), str) or not SHA256_RE.fullmatch(dataset["content_manifest_sha256"]):
                    errors.append(f"{dp} content_manifest_sha256 must be 64 hexadecimal characters")
                if not https(dataset.get("content_manifest_url")):
                    errors.append(f"{dp} content_manifest_url must be HTTPS")
                if dataset.get("commercial_use") is not True or dataset.get("derived_weights_allowed") is not True:
                    errors.append(f"{dp} commercial use and derived-weight distribution must be approved")
        evidence = rights.get("evidence_urls")
        if not isinstance(evidence, list) or not evidence or any(not https(url) for url in evidence):
            errors.append(f"{prefix} training-data evidence_urls must contain HTTPS URLs")

    qwen_roles = gguf_roles.get("qwen3_asr_06b_q8_0")
    if qwen_roles is not None and sorted(qwen_roles) != ["audio_projector", "weights"]:
        errors.append("qwen3_asr_06b_q8_0 GGUF set must contain exactly one weights artifact and one audio_projector artifact")
    if total > budget:
        errors.append(f"manifest artifact total exceeds max_models_bytes: {total} > {budget}")
    return errors


def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {Path(sys.argv[0]).name} MANIFEST.json", file=sys.stderr)
        return 2
    try:
        manifest = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        print(f"ERROR: cannot read manifest: {exc}", file=sys.stderr)
        return 2
    errors = validate(manifest)
    if errors:
        for error in errors:
            print(f"ERROR: {error}", file=sys.stderr)
        return 1
    print(f"Manifest preflight OK: {len(manifest['artifacts'])} artifact(s), {sum(a['size_bytes'] for a in manifest['artifacts'])} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
