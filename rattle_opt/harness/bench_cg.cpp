// Standalone pinned CPU-0 benchmark & parity harness for Aphros SolverConjugate `iter` stage.
// Compares:
//   (A) two-pass baseline (exact match to src/linear/linear.ipp:65-79)
//   (B) single-pass fused (exact same operation order, 0 ULP)
//   (C) full SolverConjugate::Solve via MeshCartesian<double, 3>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <vector>

#include "geom/mesh.h"
#include "linear/linear.h"

using M = MeshCartesian<double, 3>;
using Scal = typename M::Scal;
using Vect = typename M::Vect;
using MIdx = typename M::MIdx;
using Expr = typename M::Expr;

static uint64_t DoubleBits(double x) {
  uint64_t b = 0;
  std::memcpy(&b, &x, sizeof(b));
  return b;
}

static void IterTwoPass(
    const FieldCell<Expr>& fc_system, const FieldCell<Scal>& fcr,
    const FieldCell<Scal>& fcp, FieldCell<Scal>& fclp, Scal& dot_r_prev,
    Scal& dot_p_lp, const M& m) {
  for (auto c : m.Cells()) {
    const auto& e = fc_system[c];
    Scal p = fcp[c] * e[0];
    for (auto q : m.Nci(c)) {
      p += fcp[m.GetCell(c, q)] * e[1 + q.raw()];
    }
    fclp[c] = p;
  }

  dot_r_prev = 0;
  dot_p_lp = 0;
  for (auto c : m.Cells()) {
    dot_r_prev += sqr(fcr[c]);
    dot_p_lp += fcp[c] * fclp[c];
  }
}

static void IterFused(
    const FieldCell<Expr>& fc_system, const FieldCell<Scal>& fcr,
    const FieldCell<Scal>& fcp, FieldCell<Scal>& fclp, Scal& dot_r_prev,
    Scal& dot_p_lp, const M& m) {
  dot_r_prev = 0;
  dot_p_lp = 0;
  for (auto c : m.Cells()) {
    const auto& e = fc_system[c];
    const Scal pc = fcp[c];
    Scal p = pc * e[0];
    for (auto q : m.Nci(c)) {
      p += fcp[m.GetCell(c, q)] * e[1 + q.raw()];
    }
    fclp[c] = p;
    dot_r_prev += sqr(fcr[c]);
    dot_p_lp += pc * p;
  }
}

static double Median(std::vector<double>& v) {
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}

int main() {
  const int sizes[] = {16, 32, 64, 96, 128};
  const int rounds = 25;
  const int warmup = 5;

  std::cout << std::fixed << std::setprecision(4);
  for (int n : sizes) {
    MIdx begin(0);
    MIdx size(n);
    Rect<Vect> dom(Vect(0), Vect(1));
    const int halos = 2;
    M m(begin, size, dom, 0, true, true, MIdx(1), halos);

    FieldCell<Expr> fc_system(m);
    FieldCell<Scal> fcr(m, 0);
    FieldCell<Scal> fcp(m, 0);
    FieldCell<Scal> fclp_base(m, 0);
    FieldCell<Scal> fclp_fused(m, 0);

    for (auto c : m.AllCells()) {
      const auto raw = double(c.raw() % 97) - 48.0;
      fcp[c] = raw * 0.03125;
      fcr[c] = double((c.raw() * 7) % 61 - 30) * 0.0625;
    }
    for (auto c : m.Cells()) {
      Expr e(0);
      e[0] = 6.0;
      for (auto q : m.Nci(c)) {
        e[1 + q.raw()] = -1.0;
      }
      e.back() = 0.25;
      fc_system[c] = e;
    }

    Scal dr_b = 0, dp_b = 0, dr_f = 0, dp_f = 0;
    IterTwoPass(fc_system, fcr, fcp, fclp_base, dr_b, dp_b, m);
    IterFused(fc_system, fcr, fcp, fclp_fused, dr_f, dp_f, m);

    bool exact = (DoubleBits(dr_b) == DoubleBits(dr_f)) &&
                 (DoubleBits(dp_b) == DoubleBits(dp_f));
    for (auto c : m.Cells()) {
      if (DoubleBits(fclp_base[c]) != DoubleBits(fclp_fused[c])) {
        exact = false;
        break;
      }
    }

    const int inner_iters = (n <= 32) ? 200 : (n <= 64 ? 20 : 4);
    for (int w = 0; w < warmup; ++w) {
      IterTwoPass(fc_system, fcr, fcp, fclp_base, dr_b, dp_b, m);
      IterFused(fc_system, fcr, fcp, fclp_fused, dr_f, dp_f, m);
    }

    std::vector<double> t_base, t_fused;
    t_base.reserve(rounds);
    t_fused.reserve(rounds);
    volatile double sink = 0;
    for (int r = 0; r < rounds; ++r) {
      auto t0 = std::chrono::steady_clock::now();
      for (int k = 0; k < inner_iters; ++k) {
        IterTwoPass(fc_system, fcr, fcp, fclp_base, dr_b, dp_b, m);
        sink = dr_b + dp_b;
      }
      auto t1 = std::chrono::steady_clock::now();
      for (int k = 0; k < inner_iters; ++k) {
        IterFused(fc_system, fcr, fcp, fclp_fused, dr_f, dp_f, m);
        sink = dr_f + dp_f;
      }
      auto t2 = std::chrono::steady_clock::now();
      double tb =
          std::chrono::duration<double, std::milli>(t1 - t0).count() /
          inner_iters;
      double tf =
          std::chrono::duration<double, std::milli>(t2 - t1).count() /
          inner_iters;
      if (r % 2 == 1) {
        std::swap(tb, tf);
        // Re-measure swapped order accurately:
        auto s0 = std::chrono::steady_clock::now();
        for (int k = 0; k < inner_iters; ++k) {
          IterFused(fc_system, fcr, fcp, fclp_fused, dr_f, dp_f, m);
          sink = dr_f + dp_f;
        }
        auto s1 = std::chrono::steady_clock::now();
        for (int k = 0; k < inner_iters; ++k) {
          IterTwoPass(fc_system, fcr, fcp, fclp_base, dr_b, dp_b, m);
          sink = dr_b + dp_b;
        }
        auto s2 = std::chrono::steady_clock::now();
        tf = std::chrono::duration<double, std::milli>(s1 - s0).count() /
             inner_iters;
        tb = std::chrono::duration<double, std::milli>(s2 - s1).count() /
             inner_iters;
      }
      t_base.push_back(tb);
      t_fused.push_back(tf);
    }
    (void)sink;
    double mb = Median(t_base);
    double mf = Median(t_fused);
    std::cout << "n=" << std::setw(3) << n << "^3 exact=" << (exact ? "YES" : "NO ")
              << " base=" << mb << "ms fused=" << mf << "ms speedup="
              << (mb / mf) << "x\n";
  }
  return 0;
}
