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
- Change: Fuse the two `for (auto c : m.Cells())` loops into one pass, keep `pc = t.fcp[c]` and `p = t.fclp[c]` in registers, and accumulate `dot_r_prev` and `dot_p_lp` in local variables (written back to `t.dot_r_prev` and `t.dot_p_lp` after the loop) so GCC does not reload/store them through `t` on every cell write to `t.fclp[c]`.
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

## 4. Native Backport Verification (`perf/fuse-cg-iter-pass`)
- Uncontended pinned single-core benchmarks (AMD Ryzen 9 7900X3D, core 11, GCC 16.2.1, `-O3 -DNDEBUG -std=c++14 -fPIC -Wall -pedantic -Wextra -Wshadow`, matching `linear.cpp.o` flags in `src/build/build.ninja`):
  - Exact apples-to-apples `iter` stage (`ShippedTwoPass` with `t.dot_*` members vs `PatchedFused` with local accumulators, 25 interleaved rounds after 5 warmup, median):
    - `16^3`: `0.0123ms -> 0.0110ms` (**1.1137x**)
    - `24^3`: `0.0439ms -> 0.0378ms` (**1.1613x**)
    - `32^3`: `0.1019ms -> 0.0879ms` (**1.1588x**)
    - `48^3`: `0.3539ms -> 0.3051ms` (**1.1598x**)
    - `64^3`: `1.4679ms -> 1.4320ms` (**1.0251x**)
    - `96^3`: `5.6012ms -> 5.6157ms` (**0.9974x**)
    - `128^3`: `14.5103ms -> 13.5235ms` (**1.0730x**)
  - Full end-to-end `t.linear --solver conjugate --tol 1e-5 --extra "set string backend local"` (`OMP_NUM_THREADS=1`, core 11, interleaved `LD_PRELOAD` base vs opt `libaphros.so`):
    - `mesh=32^3 block=16 maxiter=1000` (21 rounds, default block size): `0.1511s -> 0.1510s` (**1.0007x**, min `0.1324s -> 0.1271s`), exact match (`iter=122`, `residual=9.78505e-06`, `max_diff_exact=3.10655e-07`).
    - `mesh=32^3 block=32 maxiter=1000` (15 rounds): `0.1070s -> 0.1034s` (**1.0354x**, min `0.1017s -> 0.0998s`), exact match.
    - `mesh=64^3 block=64 maxiter=100` (11 rounds): `0.7915s -> 0.7636s` (**1.0365x**, min `0.7580s -> 0.7388s`), exact match.
- Note on earlier CPU-0 measurement: CPU 0 was contending with other processes (`ev_bin_orig_bmi`, `bi_opt`, `rustc`); core 11 numbers above are the authoritative uncontended measurements.
- Stack frame audit (`-fstack-usage` on `linear.cpp`):
  - `SolverConjugate<MeshCartesian<double, 2>>::Imp::Solve`: `336 -> 320` bytes (-16 B)
  - `SolverConjugate<MeshCartesian<double, 3>>::Imp::Solve`: `384 -> 336` bytes (-48 B)
- Codegen audit (`SolverConjugate<MeshCartesian<double, 3>>::Imp::Solve`): 1634 -> 1556 lines (-78 lines); inner loop keeps `dot_p_lp` (`%xmm3`) and `dot_r_prev` (`%xmm4`) purely in registers instead of reloading/storing `0x140(%rbx)` and `0x150(%rbx)` on every cell.
- Native planted-bug check: replaced `dot_p_lp += pc * p;` with `dot_p_lp += pc * pc;`, rebuilt `libaphros.so`; `t.linear` diverged (`iter=1001`, `residual=84.074`, `max_diff_exact=1.06532`). Restored and rebuilt `libaphros.so`; `t.linear` matched baseline (`iter=122`, `residual=9.78505e-06`, `max_diff_exact=3.10655e-07`).
- ASan + UBSan parity check (2D 5-point + 3D 7-point stencil, `-O2 -g -std=c++14 -Wall -Wextra -pedantic -Wshadow -ffp-contract=off -fsanitize=address,undefined`): PASS across 8 sizes (`n = 0, 1, 3, 4, 5, 17, 64, 513`), 0 ULP.
- Formatter: `clang-format --dry-run --Werror -style=file src/linear/linear.ipp` passed.
