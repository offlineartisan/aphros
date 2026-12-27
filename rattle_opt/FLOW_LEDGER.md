# Flow Ledger: `cselab/aphros`

## 1. Repository & Rules Audit
- Upstream: `cselab/aphros`, default branch `master`, base SHA: `d8d3976`.
- License: MIT (`LICENSE`, Copyright 2021 ETH Zurich). Target file headers: `Copyright 2020 ETH Zurich` (`src/linear/linear.ipp`).
- AI policy: `AGENTS.md` / `CLAUDE.md` explicitly welcome coding agents.
- Open PRs: 0.
- Issue-first rule: none.
- PR template: none.
- `rattle-opt` publishing: allowed (MIT permissive).
- Formatter: `tools/format --check` (clang-format 23.1.3 via `uvx`, ruff 0.17.2).

## 2. Target & Contract
- `src/linear/linear.ipp:64-82` (`SolverConjugate<M>::Imp::Solve`, `iter` stage).
- Contract: Regime B (exact IEEE-754 binary64 operation order, 0 ULP at `-ffp-contract=off`).
- Separate defect noted (not mixed in this PR): `Reconst::SolveCubic` (`src/solver/reconst.h:38-49`) divides by `p` when `p == 0`.

## 3. Rattle Proof & FFI Verification (`rattle-opt`)
- Reused `@rattle_dsp_proofs//dsp_core`: `mul64`, `fir_mac64`, `add64`, `load_f64x4`, `fir_mac_f64x4`, `clane_f64`, `lane_f64`, `zero64`, `u32_at`, `dot_seq64`, `dot_seq_q`, `dot_lane4_q`, `dot_4way_q`, `elem_lane_f64_rec`, `canon`, `dot_4way_eq_seq_q`, `dot_4way_n_eq_seq_q`.
- Crates: `//base:aphros_base` (`check_valid_nbrs`, `stencil7_cell`, `cg_iter_two_pass_base`), `//opt:aphros_opt` (`cg_iter_fused_opt`, `cg_dots_f64x4_opt`), `//:aphros_bridge` (`libaphros_rattle.so`).
- All crates: `#![targets("x86_64-linux")]`, `#![total]`, `proved = True`, **0 axioms**, **0 `unsafe`**.
- `bazel test --jobs=2 --nocache_test_results //base/... //opt/...`: 2/2 tests PASSED (`//base:aphros_base_test`, `//opt:aphros_opt_test`).
- `bazel build --jobs=2 //:aphros_bridge //:libaphros_rattle.so`: PASSED.
- `dup_scan.py --min 2 --extra rattle_opt`: **0** duplicates of `dsp_core`.
- Codegen audit (`objdump -d bazel-bin/libaphros_rattle.so`): 90 AVX/SSE double-precision instructions (`ymm`/`vmulpd`/`vaddpd`/`vmovupd`), 0 `ud2` instructions inside kernels (2 total, only in runtime `_overflow` and `_panic` stubs).
- Rattle planted-bug check: replaced `dot_p = fir_mac64(dot_p, pc, p)` with `dot_p = fir_mac64(dot_p, rc, p)` in `opt/src/lib.rt`; `bazel test //opt:aphros_opt_test` FAILED TO BUILD (2 proof errors); restored clean code and re-tested PASSED.
- Direct C++ FFI parity (`harness/test_rattle_ffi.cpp`, `-O3 -std=c++14 -Wall -Wextra -pedantic -ffp-contract=off`): PASS across 9 sizes (`n = 0, 1, 3, 4, 5, 9, 17, 64, 513`), 0-ULP bit-exact parity for `base`, `fused`, and C++ two-pass/fused references, plus 2 precondition rejections (`-1`).

## 4. Pinned CPU-0 Benchmarks (AMD Ryzen 9 7900X3D, GCC 16.2.1, `-O3 -DNDEBUG -march=native`)
- Standalone CG `iter` stage (`harness/bench_cg.cpp`, 25 rounds interleaved after 5 warmup, median):
  - `16^3`: `0.0640ms -> 0.0415ms` (**1.5429x**, `exact=YES`)
  - `32^3`: `0.7453ms -> 0.4214ms` (**1.7686x**, `exact=YES`)
  - `64^3`: `6.9462ms -> 4.4171ms` (**1.5726x**, `exact=YES`)
  - `96^3`: `35.4269ms -> 27.0151ms` (**1.3114x**, `exact=YES`)
  - `128^3`: `74.3315ms -> 52.5620ms` (**1.4142x**, `exact=YES`)
- Baseline `t.linear --solver conjugate --tol 1e-5 --maxiter 1000 --verbose --extra "set string backend local"` (`OMP_NUM_THREADS=1`, 5 runs): `iter=122`, `residual=9.78505e-06`, `max_diff_exact=3.10655e-07`, wall times `0.587s–0.738s`.
