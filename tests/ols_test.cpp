#include "ols.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <random>
#include <stdexcept>
#include <vector>

namespace {

using Matrix = std::vector<std::vector<double>>;

}  // namespace

TEST(Ols, ExactDataGivesExactCoefficients) {
    const std::vector<double> b{1.5, -2.0, 0.25};
    Matrix X;
    std::vector<double> y;
    for (int i = 0; i < 20; ++i) {
        const double x1 = 0.1 * i;
        const double x2 = std::sin(static_cast<double>(i));
        X.push_back({1.0, x1, x2});
        y.push_back(b[0] + b[1] * x1 + b[2] * x2);
    }
    const auto res = vol::ols(X, y);
    ASSERT_EQ(res.coef.size(), 3u);
    for (std::size_t j = 0; j < 3; ++j) {
        EXPECT_NEAR(res.coef[j], b[j], 1e-10);
    }
    ASSERT_EQ(res.residuals.size(), 20u);
    for (double e : res.residuals) {
        EXPECT_NEAR(e, 0.0, 1e-10);
    }
}

TEST(Ols, NoisyRegressionWithinThreeStandardErrors) {
    const std::vector<double> b{0.5, 2.0, -1.0};
    std::mt19937_64 gen(20261206);
    std::normal_distribution<double> noise(0.0, 1.0);
    std::uniform_real_distribution<double> unif(-3.0, 3.0);

    const int n = 2000;
    Matrix X;
    std::vector<double> y;
    for (int i = 0; i < n; ++i) {
        const double x1 = unif(gen);
        const double x2 = unif(gen);
        X.push_back({1.0, x1, x2});
        y.push_back(b[0] + b[1] * x1 + b[2] * x2 + noise(gen));
    }
    const auto res = vol::ols(X, y);
    for (std::size_t j = 0; j < 3; ++j) {
        EXPECT_GT(res.std_errors[j], 0.0);
        EXPECT_LT(std::fabs(res.coef[j] - b[j]), 3.0 * res.std_errors[j]) << "j = " << j;
    }
    // s2 estimates the noise variance 1; its relative s.e. is about sqrt(2/n) ~ 0.03.
    EXPECT_NEAR(res.s2, 1.0, 0.15);
}

TEST(Ols, IdenticalColumnsThrow) {
    Matrix X;
    std::vector<double> y;
    for (int i = 0; i < 10; ++i) {
        X.push_back({1.0, 0.3 * i, 0.3 * i});
        y.push_back(static_cast<double>(i));
    }
    EXPECT_THROW(vol::ols(X, y), std::runtime_error);
}

TEST(Ols, TooFewObservationsThrow) {
    const Matrix X{{1.0, 0.0, 1.0}, {1.0, 1.0, 0.0}, {1.0, 2.0, 5.0}};
    const std::vector<double> y{1.0, 2.0, 3.0};
    EXPECT_THROW(vol::ols(X, y), std::invalid_argument);
}

TEST(Ols, SizeMismatchThrows) {
    const Matrix X{{1.0, 0.0}, {1.0, 1.0}, {1.0, 2.0}};
    EXPECT_THROW(vol::ols(X, {1.0, 2.0}), std::invalid_argument);
    EXPECT_THROW(vol::ols({}, {}), std::invalid_argument);
}

TEST(Ols, RaggedRowsThrow) {
    const Matrix X{{1.0, 0.0}, {1.0}, {1.0, 2.0}, {1.0, 3.0}};
    EXPECT_THROW(vol::ols(X, {1.0, 2.0, 3.0, 4.0}), std::invalid_argument);
}
