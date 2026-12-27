# Target Sheet: `cselab/aphros`

## Integration & Policy Rules
- **Repository:** `https://github.com/cselab/aphros` (default/base branch: `master`)
- **Effective license:** MIT (repo root `LICENSE`, Copyright (c) 2021 ETH Zurich; target files `src/linear/linear.ipp`, `src/linear/linear.h`, `src/linear/linear.cpp` carry `Copyright 2018/2020 ETH Zurich` under MIT). Permissive — `rattle-opt` may be pushed to the fork.
- **CLA / DCO:** None required in `CONTRIBUTING.md`.
- **AI policy:** Explicitly welcomes coding agents via `AGENTS.md` and `CLAUDE.md -> AGENTS.md` ("Guidance for coding agents working in this repository.").
- **Issue-first rule:** None.
- **PR template:** None (`.github/` contains only `.github/workflows/ci.yml`).
- **Formatter:** `tools/format` (clang-format 23.1.3 via `uvx` with `.clang-format`; ruff 0.17.2 with `ruff.toml`). CI runs `tools/format --check`.
- **Compiler warnings:** `src/client.cmake` enables `-Wall -pedantic -Wextra`; `add_object` adds `-Wall -Wextra -pedantic -Wshadow`.
- **Open PRs touching target files:** 0 open pull requests in `cselab/aphros`.

## Execution Targets & Backends
- **Language / standard:** C++14 (`CMAKE_CXX_STANDARD 14`, `CMAKE_CXX_EXTENSIONS OFF`), CMake out-of-source builds.
- **Default shipped build flags:** `Release` (`-O3 -DNDEBUG`), `USE_AVX=ON` (adds `-march=native` in `src/CMakeLists.txt:97-99`), `USE_OPENMP=ON`, `USE_DIM2=ON`, `USE_DIM3=ON`, `USE_BACKEND_LOCAL=ON`.
- **Local verification configuration:** MPI/HDF/HYPRE/FPZIP/Cubism/Native/Explorer/mfer/conf2py disabled (`-DUSE_MPI=0 -DUSE_HDF=0 -DFIND_HDF=0 -DUSE_HYPRE=0 -DUSE_FPZIP=0 -DUSE_BACKEND_CUBISM=0 -DUSE_BACKEND_NATIVE=0 -DUSE_DIM1=0 -DUSE_DIM2=1 -DUSE_DIM3=1 -DUSE_DIM4=0 -DUSE_EXPLORER=0 -DUSE_MFER=0 -DUSE_CONF2PY=0 -DUSE_TESTS=1`).
- **FP contraction:** Default GCC x86-64 behavior with `-march=native` (FMA enabled on Zen 4); parity tested under both `-ffp-contract=off` and default `-O3 -march=native`.
- **Host:** AMD Ryzen 9 7900X3D (12-Core, 24 threads, x86-64 Linux, 384 KiB L1d total / 32 KiB per core), GCC 16.2.1, CMake 4.5.1, Ninja.

## Target Function & Shipped Impact Map
- **File:** `src/linear/linear.ipp:64-82` (template explicitly instantiated for `dim=2,3` in `src/linear/linear.cpp`).
- **Symbol:** `linear::SolverConjugate<M>::Imp::Solve` (`iter` stage).
- **Shipped callers:** `ModuleLinearConjugate` (`"conjugate"`), linked via `FORCE_LINK(linear_conjugate)` in `src/util/linear.ipp:19` (used by `Hydro`, `Proj`, `Simple` when configured with `linsolver_* conjugate`), `src/test/linear/main.cpp:155`, and `src/test/embed_potential/main.cpp:209`.
- **Operation:** In the `iter` stage:
  1. Loop 1 (`lines 65-72`): computes `t.fclp[c] = e[0] * t.fcp[c] + sum_q e[1 + q] * t.fcp[GetCell(c, q)]` for every `c : m.Cells()`.
  2. Loop 2 (`lines 76-79`): computes `t.dot_r_prev += sqr(t.fcr[c])` and `t.dot_p_lp += t.fcp[c] * t.fclp[c]` for every `c : m.Cells()`.
- **Optimization:** Fuse both loops into a single `for (auto c : m.Cells())` pass, keeping `t.fcp[c]` and `p = t.fclp[c]` in registers and avoiding a second full sweep over `m.Cells()`, `t.fcp`, and `t.fclp`.
- **Secondary note (out of scope for this perf PR):** `Reconst::SolveCubic` (`src/solver/reconst.h:38-49`) divides by `p` without handling `p == 0`. Left untouched here to keep this PR single-topic.

## Numerical Contract
- **Regime B (0 ULP exact operation order):**
  - `t.fclp[c]` computation is identical: `p = pc * e[0]; for q: p += t.fcp[GetCell(c, q)] * e[1 + q]; t.fclp[c] = p;`.
  - `t.dot_r_prev` and `t.dot_p_lp` accumulate over the exact same `m.Cells()` traversal order with identical mul+add order.
  - Under `-ffp-contract=off` (and on Rattle x86-64 Linux kernels), results are 0 ULP identical to unmodified upstream.

## Stack Budget & Verification Coverage
- **Stack budget:** No large stack arrays introduced; only two loop-local scalar `Scal` temporaries (`pc`, `p`). Check with `-fstack-usage` on `linear.cpp`.
- **Run locally:** CMake build of `libaphros.so` and `t.linear`, standalone C++ CG parity & benchmark harness using `backend local`, ASan+UBSan, planted-bug checks, `tools/format --check`, Rattle `bazel test` + `libaphros_rattle.so` FFI parity.
- **Not tested:** MPI (`backend native`, `cubismnc`), HYPRE, OpenCL, AMGX, HDF5, ARM64/macOS/Emscripten.
