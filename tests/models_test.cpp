#include "har_model.hpp"
#include "naive_model.hpp"
#include "vol_model.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <random>
#include <stdexcept>
#include <vector>

namespace {

double mean_last(const std::vector<double>& x, std::size_t len) {
    double s = 0.0;
    for (std::size_t i = x.size() - len; i < x.size(); ++i) {
        s += x[i];
    }
    return s / static_cast<double>(len);
}

// HAR series with b0 = 0.1, bd = 0.4, bw = 0.3, bm = 0.2 and N(0, 0.1^2) noise,
// started from 22 values of 1.0; the first `burn_in` values are dropped.
std::vector<double> simulate_har(std::size_t n, std::size_t burn_in, std::uint64_t seed) {
    std::mt19937_64 gen(seed);
    std::normal_distribution<double> noise(0.0, 0.1);
    std::vector<double> x(22, 1.0);
    while (x.size() < n) {
        const double next = 0.1 + 0.4 * x.back() + 0.3 * mean_last(x, 5) +
                            0.2 * mean_last(x, 22) + noise(gen);
        x.push_back(next);
    }
    return {x.begin() + static_cast<std::ptrdiff_t>(burn_in), x.end()};
}

double param(const std::vector<std::pair<std::string, double>>& p, const std::string& name) {
    for (const auto& [k, v] : p) {
        if (k == name) {
            return v;
        }
    }
    ADD_FAILURE() << "no parameter " << name;
    return NAN;
}

}  // namespace

// Seed 2026. With seed 42 bd deviated by 3.6 SE; a run over 200 seeds showed unbiased estimates
// and about 1/200 failures at the 3*SE tolerance. Another compiler's std::normal_distribution
// produces different numbers, so the test may fail there with that probability.
TEST(HarModel, RecoversSimulatedCoefficients) {
    const auto x = simulate_har(5000, 500, 2026);
    vol::HarModel har;
    har.fit(x);
    const auto p = har.params();
    const auto se = har.std_errors();
    const std::vector<std::pair<std::string, double>> truth{
        {"b0", 0.1}, {"bd", 0.4}, {"bw", 0.3}, {"bm", 0.2}};
    for (const auto& [name, value] : truth) {
        const double s = param(se, name);
        EXPECT_GT(s, 0.0) << name;
        EXPECT_LT(std::fabs(param(p, name) - value), 3.0 * s) << name;
    }
}

TEST(HarModel, ScaleInvariance) {
    const auto x = simulate_har(1500, 500, 7);
    std::vector<double> small(x);
    for (double& v : small) {
        v *= 1e-4;
    }
    vol::HarModel a;
    vol::HarModel b;
    a.fit(x);
    b.fit(small);
    for (const char* name : {"bd", "bw", "bm"}) {
        EXPECT_NEAR(param(b.params(), name), param(a.params(), name), 1e-9) << name;
    }
    const double b0 = param(a.params(), "b0");
    EXPECT_NEAR(param(b.params(), "b0"), 1e-4 * b0, 1e-9 * std::fabs(1e-4 * b0));
    EXPECT_NEAR(b.forecast(), 1e-4 * a.forecast(), 1e-9 * std::fabs(1e-4 * a.forecast()));
}

TEST(HarModel, ForecastMatchesManualFormula) {
    const auto x = simulate_har(600, 100, 3);
    vol::HarModel har;
    har.fit(x);
    const auto p = har.params();
    const double manual = param(p, "b0") + param(p, "bd") * x.back() +
                          param(p, "bw") * mean_last(x, 5) + param(p, "bm") * mean_last(x, 22);
    EXPECT_NEAR(har.forecast(), manual, 1e-12 * std::fabs(manual));
}

TEST(HarModel, MinimalWindowLength) {
    const auto x = simulate_har(32 + 100, 100, 11);
    ASSERT_EQ(x.size(), 32u);
    vol::HarModel har;
    EXPECT_THROW(har.fit({x.begin() + 1, x.end()}), std::invalid_argument);
    EXPECT_NO_THROW(har.fit(x));
    EXPECT_TRUE(std::isfinite(har.forecast()));
}

TEST(HarModel, UseBeforeFitThrows) {
    vol::HarModel har;
    EXPECT_THROW(har.forecast(), std::logic_error);
    EXPECT_THROW(har.std_errors(), std::logic_error);
    EXPECT_EQ(har.name(), "har");
}

TEST(HarModel, NonPositiveMeanThrows) {
    std::vector<double> x(40, -1.0);
    vol::HarModel har;
    EXPECT_THROW(har.fit(x), std::invalid_argument);
    EXPECT_THROW(har.forecast(), std::logic_error);  // state unchanged
}

TEST(NaiveModel, ForecastIsLastValue) {
    vol::NaiveModel m;
    EXPECT_THROW(m.forecast(), std::logic_error);
    EXPECT_THROW(m.fit({}), std::invalid_argument);
    m.fit({1e-4, 3e-4, 2e-4});
    EXPECT_DOUBLE_EQ(m.forecast(), 2e-4);
    EXPECT_EQ(m.name(), "naive");
    EXPECT_TRUE(m.params().empty());
}

TEST(VolModel, BothModelsThroughInterface) {
    std::vector<std::unique_ptr<vol::IVolModel>> models;
    models.push_back(std::make_unique<vol::NaiveModel>());
    models.push_back(std::make_unique<vol::HarModel>());

    const auto x = simulate_har(700, 200, 5);
    for (const auto& m : models) {
        m->fit(x);
        EXPECT_TRUE(std::isfinite(m->forecast())) << m->name();
    }
    EXPECT_EQ(models[0]->name(), "naive");
    EXPECT_DOUBLE_EQ(models[0]->forecast(), x.back());
    EXPECT_EQ(models[1]->name(), "har");
    EXPECT_EQ(models[1]->params().size(), 4u);
}
