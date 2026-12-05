#include "ols.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

namespace vol {

namespace {

constexpr double kRelativePivotTolerance = 1e-12;

using Matrix = std::vector<std::vector<double>>;

// Reduces the augmented matrix [A | R] (A is k x k, R has any number of
// columns) to [I | A^-1 R] by Gauss-Jordan elimination with partial pivoting.
void gauss_jordan(Matrix& aug, std::size_t k) {
    double max_abs = 0.0;
    for (std::size_t i = 0; i < k; ++i) {
        for (std::size_t j = 0; j < k; ++j) {
            max_abs = std::max(max_abs, std::fabs(aug[i][j]));
        }
    }
    const double tol = kRelativePivotTolerance * max_abs;
    const std::size_t width = aug[0].size();

    for (std::size_t col = 0; col < k; ++col) {
        std::size_t piv = col;
        for (std::size_t r = col + 1; r < k; ++r) {
            if (std::fabs(aug[r][col]) > std::fabs(aug[piv][col])) {
                piv = r;
            }
        }
        if (!(std::fabs(aug[piv][col]) >= tol) || max_abs == 0.0) {
            throw std::runtime_error("ols: X'X is singular or ill-conditioned (pivot " +
                                     std::to_string(aug[piv][col]) + " in column " +
                                     std::to_string(col) + ")");
        }
        std::swap(aug[piv], aug[col]);

        const double p = aug[col][col];
        for (std::size_t j = 0; j < width; ++j) {
            aug[col][j] /= p;
        }
        for (std::size_t r = 0; r < k; ++r) {
            if (r == col) {
                continue;
            }
            const double f = aug[r][col];
            if (f == 0.0) {
                continue;
            }
            for (std::size_t j = 0; j < width; ++j) {
                aug[r][j] -= f * aug[col][j];
            }
        }
    }
}

}  // namespace

OlsResult ols(const std::vector<std::vector<double>>& X, const std::vector<double>& y) {
    const std::size_t n = X.size();
    if (y.size() != n) {
        throw std::invalid_argument("ols: X has " + std::to_string(n) + " rows but y has " +
                                    std::to_string(y.size()) + " values");
    }
    const std::size_t k = n == 0 ? 0 : X[0].size();
    if (k == 0) {
        throw std::invalid_argument("ols: X has no columns");
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (X[i].size() != k) {
            throw std::invalid_argument("ols: row " + std::to_string(i) + " of X has " +
                                        std::to_string(X[i].size()) + " values, expected " +
                                        std::to_string(k));
        }
    }
    if (n <= k) {
        throw std::invalid_argument("ols: need more observations than regressors, got n = " +
                                    std::to_string(n) + ", k = " + std::to_string(k));
    }

    // Augmented matrix [X'X | X'y | I], k x (2k + 1).
    Matrix aug(k, std::vector<double>(2 * k + 1, 0.0));
    for (std::size_t i = 0; i < n; ++i) {
        const auto& row = X[i];
        for (std::size_t a = 0; a < k; ++a) {
            for (std::size_t b = 0; b < k; ++b) {
                aug[a][b] += row[a] * row[b];
            }
            aug[a][k] += row[a] * y[i];
        }
    }
    for (std::size_t a = 0; a < k; ++a) {
        aug[a][k + 1 + a] = 1.0;
    }

    gauss_jordan(aug, k);

    OlsResult res;
    res.coef.resize(k);
    for (std::size_t a = 0; a < k; ++a) {
        res.coef[a] = aug[a][k];
    }

    res.residuals.resize(n);
    double rss = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        double fitted = 0.0;
        for (std::size_t a = 0; a < k; ++a) {
            fitted += X[i][a] * res.coef[a];
        }
        res.residuals[i] = y[i] - fitted;
        rss += res.residuals[i] * res.residuals[i];
    }
    res.s2 = rss / static_cast<double>(n - k);

    res.std_errors.resize(k);
    for (std::size_t a = 0; a < k; ++a) {
        res.std_errors[a] = std::sqrt(res.s2 * aug[a][k + 1 + a]);
    }
    return res;
}

}  // namespace vol
