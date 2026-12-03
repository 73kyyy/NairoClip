#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/bin"

cat > "$TMP/bin/curl" <<'CURL'
#!/usr/bin/env bash
touch "$CURL_MARKER"
exit 97
CURL
chmod +x "$TMP/bin/curl"

openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out "$TMP/private.pem" >/dev/null 2>&1
openssl pkey -in "$TMP/private.pem" -pubout -out "$TMP/public.pem" >/dev/null 2>&1

make_manifest() {
  local commercial="$1" derived="$2" third_party="$3" delivery="${4:-download}" size="${5:-1}" budget="${6:-1024}"
  jq -n --argjson commercial "$commercial" --argjson derived "$derived" --argjson third_party "$third_party" --arg delivery "$delivery" --argjson size "$size" --argjson budget "$budget" '{
    schema_version: 2,
    manifest_version: "rights-gate-test",
    max_models_bytes: $budget,
    artifacts: [{
      model_id: "fixture_model",
      version: "1.0",
      upstream_revision: "d9dae03",
      upstream_repo_url: "https://github.com/example/model",
      model_card_url: "https://example.com/model-card",
      path: "model.onnx",
      url: "https://example.invalid/model.onnx",
      size_bytes: $size,
      sha256: "0000000000000000000000000000000000000000000000000000000000000000",
      precision: "fp16",
      storage_precision: "fp16",
      license: "CC-BY-4.0",
      license_url: "https://creativecommons.org/licenses/by/4.0/",
      attribution_text: "Fixture model author, CC BY 4.0; source checkpoint unchanged.",
      runtime_version: "onnxruntime-test",
      opset: 17,
      input_signature: [{"name":"input","dtype":"float32","shape":[1,3,64,64]}],
      output_signature: [{"name":"output","dtype":"float32","shape":[1,2,64,64]}],
      platforms: ["android-arm64","ios-arm64"],
      delivery: $delivery,
      commercial_use_approved: $commercial,
      weight_redistribution_approved: true,
      training_data_rights: {
        status: "approved",
        commercial_training_approved: true,
        derived_weights_distribution_approved: true,
        third_party_assets_reviewed: $third_party,
        datasets: [{
          name: "Fixture dataset",
          version: "1.0",
          content_manifest_sha256: "0000000000000000000000000000000000000000000000000000000000000000",
          content_manifest_url: "https://example.com/dataset/manifest.json",
          license: "CC-BY-4.0",
          license_url: "https://creativecommons.org/licenses/by/4.0/",
          source_url: "https://example.com/dataset",
          attribution_text: "Fixture dataset, CC BY 4.0",
          commercial_use: true,
          derived_weights_allowed: $derived
        }],
        evidence_urls: ["https://example.invalid/rights"]
      }
    }]
  }' > "$TMP/manifest.json"
  openssl dgst -sha256 -sign "$TMP/private.pem" -out "$TMP/manifest.json.sig" "$TMP/manifest.json" >/dev/null 2>&1
}

assert_blocked_before_download() {
  local commercial="$1" derived="$2" third_party="$3"
  make_manifest "$commercial" "$derived" "$third_party"
  rm -f "$TMP/curl-called"
  if PATH="$TMP/bin:$PATH" CURL_MARKER="$TMP/curl-called" \
    NC_MODEL_DELIVERY=download \
    NC_MODEL_MANIFEST="$TMP/manifest.json" \
    NC_MODEL_SIGNATURE="$TMP/manifest.json.sig" \
    NC_MODEL_PUBLIC_KEY="$TMP/public.pem" \
    NC_MODELS_DIR="$TMP/models" \
    bash "$ROOT/tools/fetch_models.sh" > "$TMP/run.log" 2>&1; then
    echo "Expected the downloader to reject unapproved commercial rights." >&2
    exit 1
  fi
  if ! grep -Eq "commercial use is not explicitly approved|training-data, derived-weight or third-party-asset rights are not fully approved|签名模型清单结构预检失败" "$TMP/run.log"; then
    cat "$TMP/run.log" >&2
    echo "Downloader failed for an unexpected reason." >&2
    exit 1
  fi
  [[ ! -e "$TMP/curl-called" ]] || { echo "curl was invoked before rights approval." >&2; exit 1; }
  [[ ! -e "$TMP/models" ]] || { echo "model output directory was created before rights approval." >&2; exit 1; }
}

# Case 0: even an explicitly approved artifact may not use a forbidden model license.
make_manifest true true true
jq '.artifacts[0].license = "GPL-3.0-only"' "$TMP/manifest.json" > "$TMP/manifest.bad.json"
mv "$TMP/manifest.bad.json" "$TMP/manifest.json"
openssl dgst -sha256 -sign "$TMP/private.pem" -out "$TMP/manifest.json.sig" "$TMP/manifest.json" >/dev/null 2>&1
rm -f "$TMP/curl-called"
if PATH="$TMP/bin:$PATH" CURL_MARKER="$TMP/curl-called" \
  NC_MODEL_DELIVERY=download NC_MODEL_MANIFEST="$TMP/manifest.json" \
  NC_MODEL_SIGNATURE="$TMP/manifest.json.sig" NC_MODEL_PUBLIC_KEY="$TMP/public.pem" \
  NC_MODELS_DIR="$TMP/forbidden-license-models" bash "$ROOT/tools/fetch_models.sh" > "$TMP/license-run.log" 2>&1; then
  echo "Expected GPL-3.0-only model license to be rejected." >&2
  exit 1
fi
grep -q "model-weight license is not on the commercial-use allowlist" "$TMP/license-run.log" || { cat "$TMP/license-run.log" >&2; exit 1; }
[[ ! -e "$TMP/curl-called" ]] || { echo "curl ran before forbidden-license rejection." >&2; exit 1; }
[[ ! -e "$TMP/forbidden-license-models" ]] || { echo "Output directory was created for forbidden model license." >&2; exit 1; }

# Case 0b: a correctly signed but structurally incomplete manifest is rejected before curl.
make_manifest true true true
jq '.artifacts[0].input_signature = []' "$TMP/manifest.json" > "$TMP/manifest.bad.json"
mv "$TMP/manifest.bad.json" "$TMP/manifest.json"
openssl dgst -sha256 -sign "$TMP/private.pem" -out "$TMP/manifest.json.sig" "$TMP/manifest.json" >/dev/null 2>&1
rm -f "$TMP/curl-called"
if PATH="$TMP/bin:$PATH" CURL_MARKER="$TMP/curl-called" \
  NC_MODEL_DELIVERY=download NC_MODEL_MANIFEST="$TMP/manifest.json" \
  NC_MODEL_SIGNATURE="$TMP/manifest.json.sig" NC_MODEL_PUBLIC_KEY="$TMP/public.pem" \
  NC_MODELS_DIR="$TMP/invalid-schema-models" bash "$ROOT/tools/fetch_models.sh" > "$TMP/schema-run.log" 2>&1; then
  echo "Expected structurally incomplete signed manifest to be rejected." >&2
  exit 1
fi
grep -q "签名模型清单结构预检失败" "$TMP/schema-run.log" || { cat "$TMP/schema-run.log" >&2; exit 1; }
[[ ! -e "$TMP/curl-called" ]] || { echo "curl ran before structural manifest validation." >&2; exit 1; }
[[ ! -e "$TMP/invalid-schema-models" ]] || { echo "Output directory was created for invalid manifest." >&2; exit 1; }

assert_provenance_blocked() {
  local jq_filter="$1" name="$2"
  make_manifest true true true
  jq "$jq_filter" "$TMP/manifest.json" > "$TMP/manifest.bad.json"
  mv "$TMP/manifest.bad.json" "$TMP/manifest.json"
  openssl dgst -sha256 -sign "$TMP/private.pem" -out "$TMP/manifest.json.sig" "$TMP/manifest.json" >/dev/null 2>&1
  rm -f "$TMP/curl-called"
  if PATH="$TMP/bin:$PATH" CURL_MARKER="$TMP/curl-called" \
    NC_MODEL_DELIVERY=download NC_MODEL_MANIFEST="$TMP/manifest.json" \
    NC_MODEL_SIGNATURE="$TMP/manifest.json.sig" NC_MODEL_PUBLIC_KEY="$TMP/public.pem" \
    NC_MODELS_DIR="$TMP/$name" bash "$ROOT/tools/fetch_models.sh" > "$TMP/$name.log" 2>&1; then
    echo "Expected missing provenance evidence to be rejected: $name" >&2
    exit 1
  fi
  [[ ! -e "$TMP/curl-called" ]] || { echo "curl ran before provenance rejection: $name" >&2; exit 1; }
  [[ ! -e "$TMP/$name" ]] || { echo "Output directory created before provenance rejection: $name" >&2; exit 1; }
}

# Missing canonical model source or dataset-subset manifest must fail before any network request.
assert_provenance_blocked 'del(.artifacts[0].upstream_repo_url)' "missing-upstream-repo"
assert_provenance_blocked 'del(.artifacts[0].training_data_rights.datasets[0].content_manifest_url)' "missing-dataset-manifest"

# A Q8_0 GGUF model may be represented as a two-file weights + audio-projector set.
make_manifest true true true
jq '
  .artifacts[0] |= (
    .model_id = "qwen3_asr_06b_q8_0" |
    .format = "gguf" |
    .artifact_role = "weights" |
    .precision = "q8_0" |
    .storage_precision = "q8_0" |
    .runtime_version = "llama.cpp-b12760" |
    .runtime_revision = "d9dae03" |
    .source_model_revision = "5eb144179a02acc5e5ba31e748d22b0cf3e303b0" |
    .path = "qwen/Qwen3-ASR-0.6B-Q8_0.gguf" |
    .url = "https://example.invalid/qwen/Qwen3-ASR-0.6B-Q8_0.gguf" |
    del(.opset, .input_signature, .output_signature)
  ) |
  .artifacts += [(
    .artifacts[0] |
    .artifact_role = "audio_projector" |
    .path = "qwen/mmproj-Qwen3-ASR-0.6B-Q8_0.gguf" |
    .url = "https://example.invalid/qwen/mmproj-Qwen3-ASR-0.6B-Q8_0.gguf" |
    .sha256 = "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc"
  )]
' "$TMP/manifest.json" > "$TMP/manifest.gguf.json"
mv "$TMP/manifest.gguf.json" "$TMP/manifest.json"
openssl dgst -sha256 -sign "$TMP/private.pem" -out "$TMP/manifest.json.sig" "$TMP/manifest.json" >/dev/null 2>&1
rm -f "$TMP/curl-called"
set +e
PATH="$TMP/bin:$PATH" CURL_MARKER="$TMP/curl-called" \
  NC_MODEL_DELIVERY=download NC_MODEL_MANIFEST="$TMP/manifest.json" \
  NC_MODEL_SIGNATURE="$TMP/manifest.json.sig" NC_MODEL_PUBLIC_KEY="$TMP/public.pem" \
  NC_MODELS_DIR="$TMP/gguf-models" bash "$ROOT/tools/fetch_models.sh" > "$TMP/gguf-run.log" 2>&1
gguf_rc=$?
set -e
[[ "$gguf_rc" -ne 0 ]] || { echo "Expected fake curl to stop the GGUF download test." >&2; exit 1; }
[[ -e "$TMP/curl-called" ]] || { cat "$TMP/gguf-run.log" >&2; echo "Valid GGUF Q8_0 pair was rejected before download." >&2; exit 1; }

# Case 1: model weights have no explicit commercial-use approval.
assert_blocked_before_download false true true
# Case 2: the model is approved, but its training dataset does not clear derivative-weight distribution.
assert_blocked_before_download true false true
assert_blocked_before_download true true false

# A 1.5 GB model payload remains below the unified 1.8 GB decimal budget.
# Reaching the fake curl proves the old 1.3 GiB download-partition cap is gone.
make_manifest true true true download 1 1500000000
rm -f "$TMP/curl-called"
set +e
PATH="$TMP/bin:$PATH" CURL_MARKER="$TMP/curl-called" \
  NC_MODEL_DELIVERY=download \
  NC_MODEL_MANIFEST="$TMP/manifest.json" \
  NC_MODEL_SIGNATURE="$TMP/manifest.json.sig" \
  NC_MODEL_PUBLIC_KEY="$TMP/public.pem" \
  NC_MODELS_DIR="$TMP/download-models" \
  bash "$ROOT/tools/fetch_models.sh" > "$TMP/download-run.log" 2>&1
download_rc=$?
set -e
[[ "$download_rc" -ne 0 ]] || { echo "Expected fake curl to stop the download budget test." >&2; exit 1; }
[[ -e "$TMP/curl-called" ]] || { cat "$TMP/download-run.log" >&2; echo "1.5 GB manifest budget was rejected before download." >&2; exit 1; }

# This is only a pre-download per-artifact staging test; the final packaged APK still has an independent 500 MB cap.
# The fake curl deliberately fails after marking invocation; reaching it proves
# the manifest preflight did not reject the artifact on the obsolete cap.
make_manifest true true true apk 524288001 1800000000
rm -f "$TMP/curl-called"
set +e
PATH="$TMP/bin:$PATH" CURL_MARKER="$TMP/curl-called" \
  NC_MODEL_DELIVERY=apk \
  NC_MODEL_MANIFEST="$TMP/manifest.json" \
  NC_MODEL_SIGNATURE="$TMP/manifest.json.sig" \
  NC_MODEL_PUBLIC_KEY="$TMP/public.pem" \
  NC_MODELS_DIR="$TMP/apk-models" \
  bash "$ROOT/tools/fetch_models.sh" > "$TMP/apk-run.log" 2>&1
apk_rc=$?
set -e
[[ "$apk_rc" -ne 0 ]] || { echo "Expected fake curl to stop the APK staging test." >&2; exit 1; }
[[ -e "$TMP/curl-called" ]] || { cat "$TMP/apk-run.log" >&2; echo "APK model payload was rejected by a per-artifact staging cap." >&2; exit 1; }
if grep -q "超过当前 delivery 分区预算" "$TMP/apk-run.log"; then
  cat "$TMP/apk-run.log" >&2
  echo "APK model exceeded an unexpected staging budget." >&2
  exit 1
fi

echo "Signed-manifest rights, CC-BY-4.0 attribution, GGUF Q8_0 pair and APK artifact preflight: OK"
