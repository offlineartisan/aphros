// Direct C++ FFI parity harness comparing libaphros_rattle.so against
// unmodified Aphros CG `iter` stage (two-pass) and fused C++ backport.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

#include "aphros_rattle.h"

static uint64_t DoubleBits(double x) {
  uint64_t b = 0;
  std::memcpy(&b, &x, sizeof(b));
  return b;
}

static void CppTwoPass(
    const double* fcp, const double* fcr, const double* coeffs,
    const uint32_t* nbr_idx, double* fclp, double* out_dots, size_t n) {
  for (size_t c = 0; c < n; ++c) {
    const double* e = coeffs + c * 8;
    const uint32_t* nb = nbr_idx + c * 6;
    double p = fcp[c] * e[0];
    for (size_t q = 0; q < 6; ++q) {
      p += fcp[nb[q]] * e[1 + q];
    }
    fclp[c] = p;
  }
  double dr = 0.0;
  double dp = 0.0;
  for (size_t c = 0; c < n; ++c) {
    dr += fcr[c] * fcr[c];
    dp += fcp[c] * fclp[c];
  }
  out_dots[0] = dr;
  out_dots[1] = dp;
}

static void CppFused(
    const double* fcp, const double* fcr, const double* coeffs,
    const uint32_t* nbr_idx, double* fclp, double* out_dots, size_t n) {
  double dr = 0.0;
  double dp = 0.0;
  for (size_t c = 0; c < n; ++c) {
    const double* e = coeffs + c * 8;
    const uint32_t* nb = nbr_idx + c * 6;
    const double pc = fcp[c];
    double p = pc * e[0];
    for (size_t q = 0; q < 6; ++q) {
      p += fcp[nb[q]] * e[1 + q];
    }
    fclp[c] = p;
    const double rc = fcr[c];
    dr += rc * rc;
    dp += pc * p;
  }
  out_dots[0] = dr;
  out_dots[1] = dp;
}

int main() {
  const size_t sizes[] = {0, 1, 3, 4, 5, 9, 17, 64, 513};
  for (size_t n : sizes) {
    const size_t len = (n == 0) ? 1 : n;
    std::vector<double> fcp(len), fcr(len), coeffs(len * 8);
    std::vector<uint32_t> nbr_idx(len * 6);
    for (size_t c = 0; c < n; ++c) {
      fcp[c] = (double((c * 13) % 97) - 48.0) * 0.03125 + 1e-7 * double(c % 7);
      fcr[c] = (double((c * 29) % 61) - 30.0) * 0.0625 - 1e-6 * double(c % 5);
      double* e = coeffs.data() + c * 8;
      e[0] = 6.0 + 0.125 * double(c % 4);
      for (size_t q = 0; q < 6; ++q) {
        e[1 + q] = -1.0 + 0.0625 * double((c + q) % 3);
        nbr_idx[c * 6 + q] = static_cast<uint32_t>((c + q + 1) % n);
      }
      e[7] = 12345.0; // RHS ignored
    }

    std::vector<double> fclp_cpp_b(len, -1.0), fclp_cpp_f(len, -1.0);
    std::vector<double> fclp_rt_b(len, -1.0), fclp_rt_f(len, -1.0);
    double d_cpp_b[2] = {}, d_cpp_f[2] = {};
    double d_rt_b[2] = {}, d_rt_f[2] = {}, d_rt_s[2] = {};

    CppTwoPass(fcp.data(), fcr.data(), coeffs.data(), nbr_idx.data(),
               fclp_cpp_b.data(), d_cpp_b, n);
    CppFused(fcp.data(), fcr.data(), coeffs.data(), nbr_idx.data(),
             fclp_cpp_f.data(), d_cpp_f, n);

    int rc1 = aphros_rattle_cg_iter_base(
        fcp.data(), fcp.size(), fcr.data(), fcr.size(),
        coeffs.data(), coeffs.size(), nbr_idx.data(), nbr_idx.size(),
        fclp_rt_b.data(), fclp_rt_b.size(), d_rt_b, 2, n);
    int rc2 = aphros_rattle_cg_iter_fused(
        fcp.data(), fcp.size(), fcr.data(), fcr.size(),
        coeffs.data(), coeffs.size(), nbr_idx.data(), nbr_idx.size(),
        fclp_rt_f.data(), fclp_rt_f.size(), d_rt_f, 2, n);
    int rc3 = aphros_rattle_cg_dots_f64x4(
        fcp.data(), fcp.size(), fcr.data(), fcr.size(),
        fclp_rt_f.data(), fclp_rt_f.size(), d_rt_s, 2, n);

    if (rc1 != 0 || rc2 != 0 || rc3 != 0) {
      std::cerr << "FAIL return code at n=" << n << "\n";
      return 1;
    }

    for (size_t c = 0; c < n; ++c) {
      uint64_t b0 = DoubleBits(fclp_cpp_b[c]);
      if (b0 != DoubleBits(fclp_cpp_f[c]) ||
          b0 != DoubleBits(fclp_rt_b[c]) ||
          b0 != DoubleBits(fclp_rt_f[c])) {
        std::cerr << "FAIL fclp mismatch at n=" << n << " c=" << c << "\n";
        return 1;
      }
    }
    if (DoubleBits(d_cpp_b[0]) != DoubleBits(d_cpp_f[0]) ||
        DoubleBits(d_cpp_b[0]) != DoubleBits(d_rt_b[0]) ||
        DoubleBits(d_cpp_b[0]) != DoubleBits(d_rt_f[0]) ||
        DoubleBits(d_cpp_b[1]) != DoubleBits(d_cpp_f[1]) ||
        DoubleBits(d_cpp_b[1]) != DoubleBits(d_rt_b[1]) ||
        DoubleBits(d_cpp_b[1]) != DoubleBits(d_rt_f[1])) {
      std::cerr << "FAIL dot mismatch at n=" << n << "\n";
      return 1;
    }
    double tol = 1e-11 * (1.0 + std::fabs(d_cpp_b[0]) + std::fabs(d_cpp_b[1]));
    if (std::fabs(d_cpp_b[0] - d_rt_s[0]) > tol ||
        std::fabs(d_cpp_b[1] - d_rt_s[1]) > tol) {
      std::cerr << "FAIL simd dot tolerance at n=" << n << "\n";
      return 1;
    }
  }

  // Negative precondition tests (bounds check in Rattle C ABI bridge).
  double d[2] = {0.0, 0.0};
  double c8[8] = {};
  uint32_t bad_nbr[6] = {0, 0, 99, 0, 0, 0};
  if (aphros_rattle_cg_iter_fused(d, 1, d, 1, c8, 8, bad_nbr, 6, d, 1, d, 2, 1) != -1) {
    std::cerr << "FAIL: out-of-bounds neighbor accepted\n";
    return 1;
  }
  uint32_t ok_nbr[6] = {0, 0, 0, 0, 0, 0};
  if (aphros_rattle_cg_iter_base(d, 1, d, 1, c8, 8, ok_nbr, 6, d, 1, d, 1, 1) != -1) {
    std::cerr << "FAIL: wrong out_dots_len accepted\n";
    return 1;
  }
  std::cout << "PASS: 9 sizes (0..513) 0-ULP bit-exact parity + 2 precondition rejections\n";
  return 0;
}
