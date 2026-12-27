#!/usr/bin/env bash
set -euo pipefail

RO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RATTLE_DSP="${RATTLE_DSP:-$HOME/rattle}"
CACHE="${RATTLE_BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}"

cd "$RO_DIR"
bazel test \
  --override_module=rattle="${RATTLE_DSP}/rattle" \
  --override_module=rattle_dsp_proofs="${RATTLE_DSP}/proofs" \
  --disk_cache="$CACHE" \
  --jobs=2 \
  --nocache_test_results \
  //base/... //opt/...

bazel build \
  --override_module=rattle="${RATTLE_DSP}/rattle" \
  --override_module=rattle_dsp_proofs="${RATTLE_DSP}/proofs" \
  --disk_cache="$CACHE" \
  --jobs=2 \
  //:aphros_bridge //:libaphros_rattle.so

python3 "${RATTLE_DSP}/docs/dsp/tools/dup_scan.py" --min 2 --extra "$RO_DIR"

g++ -O3 -std=c++14 -Wall -Wextra -pedantic -ffp-contract=off \
  -Iinclude harness/test_rattle_ffi.cpp \
  -Lbazel-bin -Wl,-rpath,"${RO_DIR}/bazel-bin" -laphros_rattle \
  -o /tmp/aphros_test_rattle_ffi
taskset -c 0 /tmp/aphros_test_rattle_ffi
rm -f /tmp/aphros_test_rattle_ffi
