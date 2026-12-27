#!/usr/bin/env bash

set -Eeuo pipefail

packager=${1:?packager path required}
source_dir=${2:?source directory required}
work_dir=${3:?work directory required}

mkdir -p "$work_dir"
test_root=$(mktemp -d "$work_dir/wasm-release-package-test.XXXXXX")
trap 'rm -rf -- "$test_root"' EXIT

python3 - "$source_dir" "$test_root/plugins.json" <<'PY'
import json
from pathlib import Path
import sys
sys.path.insert(0, str(Path(sys.argv[1]) / "cmake"))
from release_catalog import ENUMS, write_json
write_json(Path(sys.argv[2]), {
    "schema_version": 2, "version": "9.8.7", "enum_values": ENUMS,
    "plugins": [{"id": "fixture", "module_name": "fixture", "name": "Fixture",
                 "author": "Test", "explanation": None, "plugin_type": 0,
                 "color_model": 0, "frei0r_version": 1, "major_version": 1,
                 "minor_version": 0, "num_params": 0, "parameters": [],
                 "update": True, "update2": False}],
})
PY

make_fixture() {
  local platform=$1
  local build_dir="$test_root/build-$platform"
  mkdir -p "$build_dir/test"
  printf 'archive-%s\n' "$platform" > "$build_dir/libfrei0r-bundle-static.a"
  printf 'FREI0R_BUNDLE_RESOLVED_TARGETS:INTERNAL=fixture\n' > "$build_dir/CMakeCache.txt"
  case "$platform" in
    wasi)
      printf 'registry\n' > "$build_dir/test/bundle-registry-wasi.wasm"
      printf 'consumer\n' > "$build_dir/test/bundle-wasi-consumer.wasm"
      ;;
    emscripten)
      printf 'registry-js\n' > "$build_dir/test/bundle-registry-emscripten.js"
      printf 'registry-wasm\n' > "$build_dir/test/bundle-registry-emscripten.wasm"
      printf 'consumer-js\n' > "$build_dir/test/bundle-emscripten-consumer.js"
      printf 'consumer-wasm\n' > "$build_dir/test/bundle-emscripten-consumer.wasm"
      ;;
  esac
}

verify_package() {
  local platform=$1
  local package_name="frei0r-9.8.7_${platform}"
  local archive="$test_root/dist-$platform/${package_name}.tar.gz"
  local extract_dir="$test_root/extract-$platform"

  "$packager" "$platform" 9.8.7 test-sdk \
    "$test_root/build-$platform" "$test_root/dist-$platform" "$test_root/plugins.json"
  [[ -f "$archive" ]]
  mkdir -p "$extract_dir"
  tar -xzf "$archive" -C "$extract_dir"
  (
    cd "$extract_dir/$package_name"
    sha256sum -c SHA256SUMS.txt
  )
  local manifest="$extract_dir/$package_name/manifest.json"
  grep -Fq "\"target\":" "$manifest"
  grep -Fq '"input": "deterministic-noise"' "$manifest"
  grep -Fq '"frames_per_plugin": 3' "$manifest"
  grep -Fq '"parameters": "varied"' "$manifest"
  [[ -f "$extract_dir/$package_name/include/frei0r.h" ]]
  [[ -f "$extract_dir/$package_name/include/frei0r/bundle.h" ]]
  [[ -f "$extract_dir/$package_name/lib/libfrei0r-bundle-static.a" ]]
  cmp "$test_root/plugins.json" "$extract_dir/$package_name/plugins.json"
  [[ -f "$extract_dir/$package_name/plugin-inventory.json" ]]
  grep -Fq '"catalog": "plugins.json"' "$manifest"
}

[[ -f "$source_dir/include/frei0r.h" ]]
make_fixture wasi
make_fixture emscripten
verify_package wasi
verify_package emscripten
