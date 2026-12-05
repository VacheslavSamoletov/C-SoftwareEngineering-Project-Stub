/**
 * \file ols.hpp
 * \brief Ordinary least squares via normal equations and Gaussian elimination.
 *
 * Own implementation by AGENTS.md ("Models"): no linear-algebra libraries.
 */

#pragma once

#include <vector>

namespace vol {

/**
 * \brief Result of an OLS fit y = X b + e.
 */
struct OlsResult {
    std::vector<double> coef;        ///< Estimated coefficients b, size k.
    std::vector<double> std_errors;  ///< sqrt(s2 * diag((X'X)^-1)), size k.
    std::vector<double> residuals;   ///< y - X b, size n.
    double s2 = 0.0;                 ///< Residual variance RSS / (n - k).
};

/**
 * \brief Fits y = X b + e by ordinary least squares.
 *
 * Solves the normal equations X'X b = X'y by Gaussian elimination with
 * partial pivoting; the same elimination gives (X'X)^-1 for the standard
 * errors. A column of ones, if needed, must be added by the caller.
 *
 * \param X Regressor matrix, n rows of k values each.
 * \param y Dependent variable, n values.
 * \return Coefficients, standard errors, residuals and s2.
 * \throws std::invalid_argument If X and y differ in length, k == 0,
 *         rows have different lengths, or n <= k.
 * \throws std::runtime_error If X'X is singular: a pivot is smaller than
 *         1e-12 times the largest absolute element of X'X.
 */
OlsResult ols(const std::vector<std::vector<double>>& X, const std::vector<double>& y);

}  // namespace vol
