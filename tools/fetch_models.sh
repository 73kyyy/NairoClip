#!/usr/bin/env bash
# NairoClip signed-manifest model downloader.
# Legacy floating model URLs and obsolete model IDs are intentionally removed.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DELIVERY="${NC_MODEL_DELIVERY:-download}"
if [[ "$DELIVERY" == "apk" ]]; then DEFAULT_OUT="$ROOT/android/app/src/main/assets/models"; else DEFAULT_OUT="$ROOT/models"; fi
OUT="${NC_MODELS_DIR:-$DEFAULT_OUT}"
MANIFEST="${NC_MODEL_MANIFEST:-$ROOT/config/ai-models/manifest.json}"
SIGNATURE="${NC_MODEL_SIGNATURE:-$ROOT/config/ai-models/manifest.json.sig}"
PUBLIC_KEY="${NC_MODEL_PUBLIC_KEY:-$ROOT/keys/model-manifest-public.pem}"
ONLY="${1:-}"

die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
[[ "$DELIVERY" == "apk" || "$DELIVERY" == "download" ]] || die "NC_MODEL_DELIVERY 只能是 apk 或 download"
bytes() { wc -c < "$1" | tr -d ' '; }
safe_relative_path() {
  local value="$1" part
  [[ -n "$value" && "$value" != /* && "$value" != */ && "$value" != *\\* && "$value" != *//* ]] || return 1
  IFS=/ read -r -a parts <<< "$value"
  for part in "${parts[@]}"; do
    [[ -n "$part" && "$part" != "." && "$part" != ".." && "$part" != *:* ]] || return 1
  done
}
sha256_file() {
  if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | awk '{print $1}';
  elif command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | awk '{print $1}';
  else die "需要 sha256sum 或 shasum"; fi
}

if [[ "$OUT" != /* ]]; then OUT="$PWD/$OUT"; fi
probe="$OUT"
while [[ "$probe" != "/" && -n "$probe" ]]; do
  [[ ! -L "$probe" ]] || die "模型下载根路径及其父目录不能包含符号链接：$probe"
  next_probe="$(dirname "$probe")"
  [[ "$next_probe" != "$probe" ]] || break
  probe="$next_probe"
done
[[ -f "$MANIFEST" ]] || die "缺少已审核模型清单：$MANIFEST；未提供清单时禁止下载旧模型或浮动版本。"
[[ -f "$SIGNATURE" ]] || die "缺少模型清单签名：$SIGNATURE"
[[ -f "$PUBLIC_KEY" ]] || die "缺少受信任的模型清单公钥：$PUBLIC_KEY"
command -v jq >/dev/null 2>&1 || die "需要 jq 解析签名清单"
command -v openssl >/dev/null 2>&1 || die "需要 openssl 验证清单签名"

openssl dgst -sha256 -verify "$PUBLIC_KEY" -signature "$SIGNATURE" "$MANIFEST" >/dev/null \
  || die "模型清单签名验证失败"

command -v python3 >/dev/null 2>&1 || die "模型清单预检需要 python3"
python3 "$ROOT/tools/validate_model_manifest.py" "$MANIFEST" \
  || die "签名模型清单结构预检失败；禁止开始任何下载"

schema="$(jq -r '.schema_version // empty' "$MANIFEST")"
[[ "$schema" == "2" ]] || die "不支持的模型清单 schema_version：$schema"
manifest_rights_ok="$(jq -r '(.artifacts // []) | length > 0 and all(.[]; ((.license | type) == "string") and (.license as $license | ["Apache-2.0","MIT","BSD-2-Clause","BSD-3-Clause","ISC","Zlib","CC-BY-4.0"] | index($license)) != null and ((.license_url | type) == "string") and (.license_url | startswith("https://")) and ((.upstream_repo_url | type) == "string") and (.upstream_repo_url | startswith("https://")) and ((.model_card_url | type) == "string") and (.model_card_url | startswith("https://")) and ((.attribution_text | type) == "string") and ((.attribution_text | length) > 0) and (.commercial_use_approved == true) and (.weight_redistribution_approved == true) and (.training_data_rights.status == "approved") and (.training_data_rights.commercial_training_approved == true) and (.training_data_rights.derived_weights_distribution_approved == true) and (.training_data_rights.third_party_assets_reviewed == true) and ((.training_data_rights.datasets // []) | length > 0) and ((.training_data_rights.datasets // []) | all(.[]; ((.name | type) == "string") and ((.name | length) > 0) and ((.version | type) == "string") and ((.version | length) > 0) and ((.content_manifest_sha256 | type) == "string") and (.content_manifest_sha256 | test("^[a-fA-F0-9]{64}$")) and ((.content_manifest_url | type) == "string") and (.content_manifest_url | startswith("https://")) and ((.license | type) == "string") and ((.license | length) > 0) and ((.license_url | type) == "string") and (.license_url | startswith("https://")) and ((.source_url | type) == "string") and (.source_url | startswith("https://")) and ((.attribution_text | type) == "string") and ((.attribution_text | length) > 0) and (.commercial_use == true) and (.derived_weights_allowed == true))) and ((.training_data_rights.evidence_urls // []) | length > 0) and ((.training_data_rights.evidence_urls // []) | all(.[]; type == "string" and startswith("https://"))))' "$MANIFEST")"
[[ "$manifest_rights_ok" == "true" ]] || die "签名清单含有未通过商业使用/训练数据/权重再分发审核的模型；禁止开始任何下载。"
max_models_bytes="$(jq -r '.max_models_bytes // 0' "$MANIFEST")"
max_allowed_models_bytes=1800000000
delivery_limit="$max_models_bytes"
[[ "$max_models_bytes" =~ ^[0-9]+$ ]] && (( max_models_bytes > 0 && max_models_bytes <= max_allowed_models_bytes )) \
  || die "清单 max_models_bytes 必须大于 0 且不超过 1.8 GB（十进制，全部模型清单总预算）"
manifest_total_bytes="$(jq -r '[.artifacts[].size_bytes] | add // 0' "$MANIFEST")"
[[ "$manifest_total_bytes" =~ ^[0-9]+$ ]] && (( manifest_total_bytes > 0 && manifest_total_bytes <= delivery_limit )) \
  || die "签名清单中的 APK 内置与下载模型合计超过 max_models_bytes"

total=0
count=0
while IFS= read -r item; do
  model_id="$(jq -r '.model_id // empty' <<<"$item")"
  rel="$(jq -r '.path // empty' <<<"$item")"
  url="$(jq -r '.url // empty' <<<"$item")"
  expected_size="$(jq -r '.size_bytes // 0' <<<"$item")"
  expected_sha="$(jq -r '.sha256 // empty' <<<"$item")"
  artifact_format="$(jq -r '.format // "onnx"' <<<"$item")"
  artifact_role="$(jq -r '.artifact_role // empty' <<<"$item")"
  runtime_revision="$(jq -r '.runtime_revision // empty' <<<"$item")"
  source_model_revision="$(jq -r '.source_model_revision // empty' <<<"$item")"
  precision="$(jq -r '.precision // empty' <<<"$item")"
  storage_precision="$(jq -r '.storage_precision // empty' <<<"$item")"
  license="$(jq -r '.license // empty' <<<"$item")"
  license_url="$(jq -r '.license_url // empty' <<<"$item")"
  attribution_text="$(jq -r '.attribution_text // empty' <<<"$item")"
  version="$(jq -r '.version // empty' <<<"$item")"
  revision="$(jq -r '.upstream_revision // empty' <<<"$item")"
  runtime_version="$(jq -r '.runtime_version // empty' <<<"$item")"
  opset="$(jq -r '.opset // 0' <<<"$item")"
  input_count="$(jq -r '.input_signature | length' <<<"$item")"
  output_count="$(jq -r '.output_signature | length' <<<"$item")"
  delivery="$(jq -r '.delivery // empty' <<<"$item")"
  mobile_platforms_ok="$(jq -r '(.platforms | index("android-arm64") != null) and (.platforms | index("ios-arm64") != null)' <<<"$item")"

  [[ "$model_id" =~ ^[a-z0-9][a-z0-9_.-]{1,63}$ ]] || die "非法 model_id：$model_id"
  [[ -z "$ONLY" || "$ONLY" == "$model_id" ]] || continue

  commercial_use_approved="$(jq -r '.commercial_use_approved // false' <<<"$item")"
  weight_redistribution_approved="$(jq -r '.weight_redistribution_approved // false' <<<"$item")"
  training_data_status="$(jq -r '.training_data_rights.status // empty' <<<"$item")"
  commercial_training_approved="$(jq -r '.training_data_rights.commercial_training_approved // false' <<<"$item")"
  derived_weights_approved="$(jq -r '.training_data_rights.derived_weights_distribution_approved // false' <<<"$item")"
  third_party_assets_reviewed="$(jq -r '.training_data_rights.third_party_assets_reviewed // false' <<<"$item")"
  training_datasets_ok="$(jq -r '(.training_data_rights.datasets // []) as $datasets | (($datasets | length) > 0) and all($datasets[]; ((.name // "") | length > 0) and ((.version // "") | length > 0) and ((.content_manifest_sha256 // "") | test("^[a-fA-F0-9]{64}$")) and ((.content_manifest_url // "") | startswith("https://")) and ((.license // "") | length > 0) and ((.license_url // "") | startswith("https://")) and ((.source_url // "") | startswith("https://")) and ((.attribution_text // "") | length > 0) and (.commercial_use == true) and (.derived_weights_allowed == true))' <<<"$item")"
  training_evidence_ok="$(jq -r '(.training_data_rights.evidence_urls // []) as $urls | (($urls | length) > 0) and all($urls[]; type == "string" and startswith("https://"))' <<<"$item")"
  [[ "$commercial_use_approved" == "true" ]] || die "模型未获明确商业使用批准：$model_id"
  [[ "$weight_redistribution_approved" == "true" ]] || die "模型权重未获明确再分发批准：$model_id"
  [[ "$training_data_status" == "approved" && "$commercial_training_approved" == "true" && "$derived_weights_approved" == "true" && "$third_party_assets_reviewed" == "true" ]] || die "训练数据/衍生权重/第三方资产权利未通过审核：$model_id"
  [[ "$training_datasets_ok" == "true" && "$training_evidence_ok" == "true" ]] || die "训练数据集缺少版本、许可或商用权利证据：$model_id"
  safe_relative_path "$rel" || die "非法或非规范模型相对路径：$rel"
  [[ "$url" == https://* ]] || die "模型 URL 必须使用 HTTPS：$model_id"
  [[ "$expected_size" =~ ^[0-9]+$ ]] && (( expected_size > 0 )) || die "无效 size_bytes：$model_id"
  [[ "$expected_sha" =~ ^[a-fA-F0-9]{64}$ ]] || die "无效 SHA-256：$model_id/$rel"
  case "$artifact_format" in
    onnx)
      [[ "$precision" == "fp16" ]] || die "ONNX 模型必须声明 FP16 图计算：$model_id/$rel"
      [[ "$storage_precision" == "fp16" || "$storage_precision" == "fp32" ]] || die "ONNX storage_precision 必须为 fp16/fp32：$model_id/$rel"
      [[ "$opset" =~ ^[0-9]+$ ]] && (( opset > 0 )) || die "ONNX opset 无效：$model_id/$rel"
      [[ "$input_count" =~ ^[0-9]+$ ]] && (( input_count > 0 )) || die "ONNX 模型输入签名缺失：$model_id/$rel"
      [[ "$output_count" =~ ^[0-9]+$ ]] && (( output_count > 0 )) || die "ONNX 模型输出签名缺失：$model_id/$rel"
      [[ -z "$artifact_role" ]] || die "ONNX artifact 不允许声明 GGUF artifact_role：$model_id/$rel"
      ;;
    gguf)
      [[ "$precision" == "q8_0" && "$storage_precision" == "q8_0" ]] || die "GGUF 模型必须声明 Q8_0 precision/storage_precision：$model_id/$rel"
      [[ "$artifact_role" =~ ^(weights|audio_projector|auxiliary)$ ]] || die "GGUF artifact_role 无效：$model_id/$rel"
      [[ "$runtime_version" == llama.cpp-* ]] || die "GGUF 必须固定 llama.cpp 运行时版本：$model_id/$rel"
      [[ "$runtime_revision" =~ ^[a-fA-F0-9]{7,64}$ ]] || die "GGUF 必须固定 llama.cpp 源码 commit：$model_id/$rel"
      [[ "$source_model_revision" =~ ^[a-fA-F0-9]{7,64}$ ]] || die "GGUF 必须固定原始模型源码 commit：$model_id/$rel"
      [[ "$opset" == "0" && "$input_count" == "0" && "$output_count" == "0" ]] || die "GGUF 不允许声明 ONNX opset/tensor signatures：$model_id/$rel"
      ;;
    *) die "不支持的模型 artifact 格式：$artifact_format ($model_id/$rel)" ;;
  esac
  [[ "$license" =~ ^(Apache-2\.0|MIT|BSD-2-Clause|BSD-3-Clause|ISC|Zlib|CC-BY-4\.0)$ ]] || die "模型许可证不在商业使用白名单中：$model_id/$rel"
  [[ "$license_url" == https://* ]] || die "模型许可证链接缺失：$model_id/$rel"
  [[ -n "$attribution_text" ]] || die "模型权重署名/版权声明缺失：$model_id/$rel"
  upstream_repo_url="$(jq -r '.upstream_repo_url // empty' <<<"$item")"
  model_card_url="$(jq -r '.model_card_url // empty' <<<"$item")"
  [[ "$upstream_repo_url" == https://* && "$model_card_url" == https://* ]] || die "模型上游仓库/模型卡证据 URL 缺失：$model_id/$rel"
  [[ -n "$version" && "$revision" =~ ^[a-fA-F0-9]{7,64}$ && -n "$runtime_version" ]] || die "模型版本/不可变上游 commit revision/运行时版本缺失或无效：$model_id/$rel"
  [[ "$mobile_platforms_ok" == "true" ]] || die "同一模型必须同时声明 Android arm64 和 iOS arm64：$model_id"
  [[ "$delivery" == "apk" || "$delivery" == "download" ]] || die "模型 delivery 字段无效：$model_id/$rel"

  [[ "$delivery" == "$DELIVERY" ]] || continue

  dest="$OUT/$model_id/$rel"
  parent="$OUT/$model_id"
  [[ ! -L "$parent" ]] || die "模型目录不能是符号链接：$parent"
  IFS=/ read -r -a rel_parts <<< "$rel"
  for part in "${rel_parts[@]:0:${#rel_parts[@]}-1}"; do
    parent="$parent/$part"
    [[ ! -L "$parent" ]] || die "模型路径不能经过符号链接：$parent"
  done
  mkdir -p "$(dirname "$dest")"
  [[ ! -L "$dest" ]] || die "模型制品目标不能是符号链接：$dest"
  if [[ -f "$dest" ]]; then
    actual_size="$(bytes "$dest")"
    actual_sha="$(sha256_file "$dest")"
    actual_sha_lower="$(printf '%s' "$actual_sha" | tr 'A-F' 'a-f')"
    expected_sha_lower="$(printf '%s' "$expected_sha" | tr 'A-F' 'a-f')"
    if [[ "$actual_size" == "$expected_size" && "$actual_sha_lower" == "$expected_sha_lower" ]]; then
      total=$((total + expected_size)); count=$((count + 1)); continue
    fi
    rm -f "$dest"
  fi

  tmp="$dest.part"
  [[ ! -L "$tmp" ]] || die "模型临时文件不能是符号链接：$tmp"
  [[ -f "$tmp" ]] || : > "$tmp"
  partial_size="$(bytes "$tmp")"
  if (( partial_size > expected_size )); then rm -f "$tmp"; : > "$tmp"; partial_size=0; fi
  if (( partial_size == expected_size )); then
    actual_sha="$(sha256_file "$tmp")"
    actual_sha_lower="$(printf '%s' "$actual_sha" | tr 'A-F' 'a-f')"
    expected_sha_lower="$(printf '%s' "$expected_sha" | tr 'A-F' 'a-f')"
    if [[ "$actual_sha_lower" == "$expected_sha_lower" ]]; then
      mv "$tmp" "$dest"
      total=$((total + expected_size)); count=$((count + 1)); continue
    fi
    rm -f "$tmp"; : > "$tmp"; partial_size=0
  fi
  printf 'Downloading/resuming %s/%s at %s/%s bytes\n' "$model_id" "$rel" "$partial_size" "$expected_size"
  if curl --proto '=https' --proto-redir '=https' --fail --location --retry 3 --retry-delay 2 --connect-timeout 20 --max-time 7200 --continue-at - --output "$tmp" "$url"; then
    :
  else
    curl_rc=$?
    if [[ "$curl_rc" == "33" ]]; then
      rm -f "$tmp"; : > "$tmp"
      curl --proto '=https' --proto-redir '=https' --fail --location --retry 3 --retry-delay 2 --connect-timeout 20 --max-time 7200 --output "$tmp" "$url" || die "服务器不支持续传且重新下载失败：$model_id/$rel"
    else
      printf 'Download interrupted; partial data retained for resume: %s\n' "$tmp" >&2
      die "下载失败：$model_id/$rel"
    fi
  fi

  actual_size="$(bytes "$tmp")"
  [[ "$actual_size" == "$expected_size" ]] || { rm -f "$tmp"; die "文件大小不匹配：$model_id/$rel"; }
  actual_sha="$(sha256_file "$tmp")"
  actual_sha_lower="$(printf '%s' "$actual_sha" | tr 'A-F' 'a-f')"
  expected_sha_lower="$(printf '%s' "$expected_sha" | tr 'A-F' 'a-f')"
  [[ "$actual_sha_lower" == "$expected_sha_lower" ]] || { rm -f "$tmp"; die "SHA-256 不匹配：$model_id/$rel"; }

  mv "$tmp" "$dest"
  total=$((total + expected_size))
  count=$((count + 1))
  (( total <= delivery_limit )) || die "模型总量超过当前 delivery 分区预算"
done < <(jq -c '.artifacts[]' "$MANIFEST")
(( count > 0 )) || die "没有匹配到可下载模型；检查清单或 model_id 参数"
# A full-manifest run must prove both set completeness and physical footprint.
# A model_id-scoped run intentionally verifies only the selected entries above.
if [[ -z "$ONLY" ]]; then
  command -v python3 >/dev/null 2>&1 || die "完整模型集验收需要 python3"
  python3 "$ROOT/tools/verify_model_artifact_set.py" --manifest "$MANIFEST" --root "$OUT" --delivery "$DELIVERY" \
    || die "磁盘模型文件与签名清单不一致"
  audit_limit="$max_models_bytes"
  python3 "$ROOT/tools/audit_model_artifacts.py" --root "$OUT" --max-bytes "$audit_limit" \
    || die "实际模型文件体积审计失败"
fi
printf 'Verified model artifacts: %s; downloaded/verified bytes: %s\n' "$count" "$total"
