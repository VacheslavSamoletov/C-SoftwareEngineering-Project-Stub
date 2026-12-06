#include "evaluation.hpp"
#include "har_model.hpp"
#include "naive_model.hpp"
#include "vol_model.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// Remembers every window it was fitted on; forecasts the window mean.
class SpyModel final : public vol::IVolModel {
public:
    explicit SpyModel(std::vector<std::vector<double>>* windows) : windows_(windows) {}
    void fit(const std::vector<double>& rv) override {
        windows_->push_back(rv);
        double s = 0.0;
        for (double v : rv) {
            s += v;
        }
        h_ = s / static_cast<double>(rv.size());
    }
    double forecast() const override { return h_; }
    std::string name() const override { return "spy"; }
    std::vector<std::pair<std::string, double>> params() const override { return {}; }

private:
    std::vector<std::vector<double>>* windows_;
    double h_ = 0.0;
};

// Naive forecast, except when the last window value equals `trigger`:
// then it returns `bad_value` or throws, depending on `throw_on_trigger`.
class FaultyModel final : public vol::IVolModel {
public:
    FaultyModel(double trigger, bool throw_on_trigger, double bad_value = -1.0)
        : trigger_(trigger), throw_(throw_on_trigger), bad_(bad_value) {}
    void fit(const std::vector<double>& rv) override {
        if (rv.back() == trigger_ && throw_) {
            throw std::runtime_error("boom");
        }
        h_ = rv.back() == trigger_ ? bad_ : rv.back();
    }
    double forecast() const override { return h_; }
    std::string name() const override { return "faulty"; }
    std::vector<std::pair<std::string, double>> params() const override {
        return {{"h", h_}};
    }

private:
    double trigger_;
    bool throw_;
    double bad_;
    double h_ = 0.0;
};

double mean_last(const std::vector<double>& x, std::size_t len) {
    double s = 0.0;
    for (std::size_t i = x.size() - len; i < x.size(); ++i) {
        s += x[i];
    }
    return s / static_cast<double>(len);
}

// Positive HAR-like series around 1.0 (same recipe as in models_test.cpp).
std::vector<double> simulate_har(std::size_t n, std::uint64_t seed) {
    std::mt19937_64 gen(seed);
    std::normal_distribution<double> noise(0.0, 0.1);
    std::vector<double> x(22, 1.0);
    while (x.size() < n + 100) {
        x.push_back(0.1 + 0.4 * x.back() + 0.3 * mean_last(x, 5) + 0.2 * mean_last(x, 22) +
                    noise(gen));
    }
    return {x.begin() + 100, x.end()};
}

std::vector<std::unique_ptr<vol::IVolModel>> naive_and_har() {
    std::vector<std::unique_ptr<vol::IVolModel>> models;
    models.push_back(std::make_unique<vol::NaiveModel>());
    models.push_back(std::make_unique<vol::HarModel>());
    return models;
}

}  // namespace

// --- No look-ahead: written before the rolling loop -------------------------

TEST(RollingForecasts, WindowEndsStrictlyBeforeForecastDay) {
    const std::vector<double> rv{1, 2, 3, 4, 5, 6, 7, 8};
    const std::size_t w = 3;
    std::vector<std::vector<double>> windows;
    std::vector<std::unique_ptr<vol::IVolModel>> models;
    models.push_back(std::make_unique<SpyModel>(&windows));

    const auto recs = vol::rolling_forecasts(rv, models, w);
    ASSERT_EQ(windows.size(), rv.size() - w);
    ASSERT_EQ(recs.size(), rv.size() - w);
    for (std::size_t i = 0; i < recs.size(); ++i) {
        const std::size_t t = w + i;
        EXPECT_EQ(recs[i].t, t);
        EXPECT_EQ(recs[i].actual, rv[t]);
        ASSERT_EQ(windows[i].size(), w) << "T=" << t;
        EXPECT_EQ(windows[i].front(), rv[t - w]) << "T=" << t;
        EXPECT_EQ(windows[i].back(), rv[t - 1]) << "T=" << t;
    }
}

TEST(RollingForecasts, ChangingFutureDoesNotChangeForecast) {
    const auto rv = simulate_har(80, 17);
    const std::size_t w = 40;
    auto models = naive_and_har();
    const auto base = vol::rolling_forecasts(rv, models, w);
    ASSERT_EQ(base.size(), 2 * (rv.size() - w));

    for (std::size_t t : {w, w + 7, rv.size() - 1}) {
        std::vector<double> changed(rv);
        for (std::size_t j = t; j < changed.size(); ++j) {
            changed[j] *= 100.0;
        }
        auto fresh = naive_and_har();
        const auto recs = vol::rolling_forecasts(changed, fresh, w);
        ASSERT_EQ(recs.size(), base.size());
        for (std::size_t i = 0; i < recs.size(); ++i) {
            if (recs[i].t == t) {
                ASSERT_TRUE(recs[i].valid) << recs[i].reason;
                EXPECT_EQ(recs[i].forecast, base[i].forecast) << recs[i].model << " T=" << t;
            }
        }
    }
}

// --- Rolling loop -----------------------------------------------------------

TEST(RollingForecasts, NaiveWithWindowOneMatchesManual) {
    const std::vector<double> rv{1, 2, 4, 2, 1};
    std::vector<std::unique_ptr<vol::IVolModel>> models;
    models.push_back(std::make_unique<vol::NaiveModel>());
    const auto recs = vol::rolling_forecasts(rv, models, 1);
    ASSERT_EQ(recs.size(), 4u);
    for (const auto& r : recs) {
        EXPECT_EQ(r.model, "naive");
        EXPECT_TRUE(r.valid);
        EXPECT_TRUE(r.reason.empty());
        EXPECT_EQ(r.forecast, rv[r.t - 1]);
    }
    const auto m = vol::compute_metrics(recs, {"naive"});
    ASSERT_EQ(m.size(), 1u);
    // MSE: (2-1)^2, (4-2)^2, (2-4)^2, (1-2)^2 -> 10 / 4.
    EXPECT_DOUBLE_EQ(m[0].mse, 2.5);
    // QLIKE: rv/h = 2, 2, 0.5, 0.5 -> 2*(1 - ln 2) + 2*(ln 2 - 0.5) = 1, mean 0.25.
    EXPECT_NEAR(m[0].qlike, 0.25, 1e-12);
    EXPECT_EQ(m[0].n_used, 4u);
    EXPECT_EQ(m[0].n_invalid, 0u);
}

TEST(RollingForecasts, NonPositiveForecastExcludedFromAllModels) {
    const std::vector<double> rv{1, 2, 4, 2, 1};
    std::vector<std::unique_ptr<vol::IVolModel>> models;
    models.push_back(std::make_unique<vol::NaiveModel>());
    models.push_back(std::make_unique<FaultyModel>(4.0, false));  // h = -1 at T = 3
    const auto recs = vol::rolling_forecasts(rv, models, 1);
    ASSERT_EQ(recs.size(), 8u);
    std::size_t n_bad = 0;
    for (const auto& r : recs) {
        if (!r.valid) {
            ++n_bad;
            EXPECT_EQ(r.t, 3u);
            EXPECT_EQ(r.model, "faulty");
            EXPECT_EQ(r.forecast, -1.0);
            EXPECT_EQ(r.reason, "non-positive forecast");
        }
    }
    EXPECT_EQ(n_bad, 1u);

    const auto m = vol::compute_metrics(recs, {"naive", "faulty"});
    ASSERT_EQ(m.size(), 2u);
    EXPECT_EQ(m[0].model, "naive");
    EXPECT_EQ(m[1].model, "faulty");
    EXPECT_EQ(m[0].n_invalid, 0u);
    EXPECT_EQ(m[1].n_invalid, 1u);
    for (const auto& mm : m) {
        // Common days T = 1, 2, 4: MSE (1 + 4 + 1) / 3; QLIKE rv/h = 2, 2, 0.5.
        EXPECT_EQ(mm.n_used, 3u) << mm.model;
        EXPECT_DOUBLE_EQ(mm.mse, 2.0) << mm.model;
        EXPECT_NEAR(mm.qlike, (2.0 * (1.0 - std::log(2.0)) + (std::log(2.0) - 0.5)) / 3.0, 1e-12)
            << mm.model;
    }
}

TEST(RollingForecasts, NonFiniteForecastIsInvalid) {
    const std::vector<double> rv{1, 2, 4, 2, 1};
    std::vector<std::unique_ptr<vol::IVolModel>> models;
    models.push_back(
        std::make_unique<FaultyModel>(4.0, false, std::numeric_limits<double>::quiet_NaN()));
    const auto recs = vol::rolling_forecasts(rv, models, 1);
    ASSERT_EQ(recs.size(), 4u);
    EXPECT_FALSE(recs[2].valid);
    EXPECT_EQ(recs[2].reason, "non-finite forecast");
}

TEST(RollingForecasts, ThrowingFitIsInvalidAndLoopContinues) {
    const std::vector<double> rv{1, 2, 4, 2, 1};
    std::vector<std::unique_ptr<vol::IVolModel>> models;
    models.push_back(std::make_unique<FaultyModel>(4.0, true));  // throws at T = 3
    const auto recs = vol::rolling_forecasts(rv, models, 1);
    ASSERT_EQ(recs.size(), 4u);
    EXPECT_FALSE(recs[2].valid);
    EXPECT_EQ(recs[2].t, 3u);
    EXPECT_NE(recs[2].reason.find("fit failed"), std::string::npos);
    EXPECT_NE(recs[2].reason.find("boom"), std::string::npos);
    EXPECT_TRUE(std::isnan(recs[2].forecast));
    EXPECT_TRUE(recs[2].params.empty());
    EXPECT_TRUE(recs[3].valid);  // the loop went on
    EXPECT_EQ(recs[3].forecast, 2.0);
    EXPECT_EQ(recs[3].params.size(), 1u);
}

TEST(RollingForecasts, ShortSeriesAndBadArguments) {
    const std::vector<double> rv{1, 2, 3};
    auto models = naive_and_har();
    EXPECT_TRUE(vol::rolling_forecasts(rv, models, 3).empty());
    EXPECT_TRUE(vol::rolling_forecasts(rv, models, 10).empty());
    EXPECT_THROW(vol::rolling_forecasts(rv, models, 0), std::invalid_argument);

    std::vector<std::unique_ptr<vol::IVolModel>> none;
    EXPECT_THROW(vol::rolling_forecasts(rv, none, 1), std::invalid_argument);
    std::vector<std::unique_ptr<vol::IVolModel>> with_null;
    with_null.push_back(nullptr);
    EXPECT_THROW(vol::rolling_forecasts(rv, with_null, 1), std::invalid_argument);

    EXPECT_THROW(vol::rolling_forecasts({1, 0, 3}, models, 1), std::invalid_argument);
    EXPECT_THROW(vol::rolling_forecasts({1, -2, 3}, models, 1), std::invalid_argument);
    EXPECT_THROW(vol::rolling_forecasts({1, std::nan(""), 3}, models, 1), std::invalid_argument);
}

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
