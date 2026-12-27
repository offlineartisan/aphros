/* C ABI header for libaphros_rattle.so (x86-64 Linux). */
#ifndef APHROS_RATTLE_H
#define APHROS_RATTLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Two-pass baseline CG `iter` stage (3D 7-point stencil + dual dot products).
 * Preconditions:
 *   - All pointers non-NULL, `fclp` and `out_dots` non-aliasing with inputs/each other.
 *   - `n <= fcp_len`, `n <= fcr_len`, `n <= fclp_len`, `out_dots_len == 2`.
 *   - `n * 8 <= coeffs_len`, `n * 6 <= nbr_idx_len`.
 *   - For all `j < n * 6`, `nbr_idx[j] < fcp_len`.
 * Returns 0 on success, -1 on precondition failure.
 */
int32_t aphros_rattle_cg_iter_base(
    const double* fcp_ptr, size_t fcp_len,
    const double* fcr_ptr, size_t fcr_len,
    const double* coeffs_ptr, size_t coeffs_len,
    const uint32_t* nbr_idx_ptr, size_t nbr_idx_len,
    double* fclp_ptr, size_t fclp_len,
    double* out_dots_ptr, size_t out_dots_len,
    size_t n);

/*
 * Single-pass fused CG `iter` stage (0 ULP exact vs `aphros_rattle_cg_iter_base`).
 * Same preconditions and return convention as `aphros_rattle_cg_iter_base`.
 */
int32_t aphros_rattle_cg_iter_fused(
    const double* fcp_ptr, size_t fcp_len,
    const double* fcr_ptr, size_t fcr_len,
    const double* coeffs_ptr, size_t coeffs_len,
    const uint32_t* nbr_idx_ptr, size_t nbr_idx_len,
    double* fclp_ptr, size_t fclp_len,
    double* out_dots_ptr, size_t out_dots_len,
    size_t n);

/*
 * Fused 4-lane AVX2 `f64x4` dual dot-product reduction (`sum fcr^2`, `sum fcp * fclp`).
 * Preconditions:
 *   - All pointers non-NULL, `out_dots` non-aliasing with inputs.
 *   - `n <= fcp_len`, `n <= fcr_len`, `n <= fclp_len`, `out_dots_len == 2`.
 * Returns 0 on success, -1 on precondition failure.
 */
int32_t aphros_rattle_cg_dots_f64x4(
    const double* fcp_ptr, size_t fcp_len,
    const double* fcr_ptr, size_t fcr_len,
    const double* fclp_ptr, size_t fclp_len,
    double* out_dots_ptr, size_t out_dots_len,
    size_t n);

#ifdef __cplusplus
}
#endif

#endif /* APHROS_RATTLE_H */
