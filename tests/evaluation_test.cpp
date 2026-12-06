#include "evaluation.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <stdexcept>
#include <vector>

// --- Losses and metrics -----------------------------------------------------

TEST(Losses, MatchManualOnFivePoints) {
    const std::vector<double> rv{1, 2, 3, 4, 5};
    const std::vector<double> h{2, 2, 1, 5, 4};
    const std::vector<double> mse{1, 0, 4, 1, 1};
    // rv/h - ln(rv/h) - 1 for rv/h = 0.5, 1, 3, 0.8, 1.25.
    const std::vector<double> qlike{0.193147181, 0.0, 0.901387711, 0.023143551, 0.026856449};
    for (std::size_t i = 0; i < rv.size(); ++i) {
        EXPECT_DOUBLE_EQ(vol::mse_loss(rv[i], h[i]), mse[i]) << i;
        EXPECT_NEAR(vol::qlike_loss(rv[i], h[i]), qlike[i], 1e-9) << i;
    }
}

TEST(Losses, QlikeZeroOnlyAtTruth) {
    EXPECT_DOUBLE_EQ(vol::qlike_loss(2e-4, 2e-4), 0.0);
    EXPECT_GT(vol::qlike_loss(2e-4, 1e-4), 0.0);
    EXPECT_GT(vol::qlike_loss(2e-4, 3e-4), 0.0);
    EXPECT_THROW(vol::qlike_loss(1.0, 0.0), std::domain_error);
    EXPECT_THROW(vol::qlike_loss(1.0, -1.0), std::domain_error);
    EXPECT_THROW(vol::qlike_loss(0.0, 1.0), std::domain_error);
}

TEST(Metrics, CommonDaysAcrossModels) {
    // Model "a" is invalid at T = 1, model "b" at T = 2: only T = 0 and T = 3 count.
    const double nan = std::nan("");
    std::vector<vol::ForecastRecord> recs{
        {0, "a", 1.0, 2.0, true, "", {}},  {0, "b", 2.0, 2.0, true, "", {}},
        {1, "a", -1., 2.0, false, "x", {}}, {1, "b", 1.0, 2.0, true, "", {}},
        {2, "a", 1.0, 1.0, true, "", {}},  {2, "b", nan, 1.0, false, "y", {}},
        {3, "a", 4.0, 2.0, true, "", {}},  {3, "b", 2.0, 2.0, true, "", {}},
    };
    const auto m = vol::compute_metrics(recs, {"a", "b"});
    ASSERT_EQ(m.size(), 2u);
    EXPECT_EQ(m[0].n_used, 2u);
    EXPECT_EQ(m[1].n_used, 2u);
    EXPECT_EQ(m[0].n_invalid, 1u);
    EXPECT_EQ(m[1].n_invalid, 1u);
    EXPECT_DOUBLE_EQ(m[0].mse, (1.0 + 4.0) / 2.0);
    EXPECT_NEAR(m[0].qlike, (vol::qlike_loss(2, 1) + vol::qlike_loss(2, 4)) / 2.0, 1e-15);
    EXPECT_DOUBLE_EQ(m[1].mse, 0.0);
    EXPECT_DOUBLE_EQ(m[1].qlike, 0.0);

    const auto empty = vol::compute_metrics({}, {"a"});
    ASSERT_EQ(empty.size(), 1u);
    EXPECT_EQ(empty[0].n_used, 0u);
    EXPECT_TRUE(std::isnan(empty[0].mse));
    EXPECT_TRUE(std::isnan(empty[0].qlike));
}
