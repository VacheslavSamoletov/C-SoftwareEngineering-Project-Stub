#include "har_model.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

#include "ols.hpp"

namespace vol {

namespace {

constexpr std::size_t kWeek = 5;
constexpr std::size_t kMonth = 22;

const char* const kNames[4] = {"b0", "bd", "bw", "bm"};

// Mean of x[end - len + 1 .. end].
double mean_tail(const std::vector<double>& x, std::size_t end, std::size_t len) {
    double s = 0.0;
    for (std::size_t i = end + 1 - len; i <= end; ++i) {
        s += x[i];
    }
    return s / static_cast<double>(len);
}

std::vector<double> regressors(const std::vector<double>& z, std::size_t t) {
    return {1.0, z[t], mean_tail(z, t, kWeek), mean_tail(z, t, kMonth)};
}

}  // namespace

void HarModel::fit(const std::vector<double>& rv) {
    const std::size_t n = rv.size();
    if (n < kMinObservations) {
        throw std::invalid_argument("HarModel::fit: need at least " +
                                    std::to_string(kMinObservations) + " RV values, got " +
                                    std::to_string(n));
    }
    double mean = 0.0;
    for (double v : rv) {
        mean += v;
    }
    mean /= static_cast<double>(n);
    if (!(mean > 0.0) || !std::isfinite(mean)) {
        throw std::invalid_argument("HarModel::fit: mean RV of the window must be positive "
                                    "and finite, got " + std::to_string(mean));
    }

    std::vector<double> z(n);
    for (std::size_t i = 0; i < n; ++i) {
        z[i] = rv[i] / mean;
    }

    std::vector<std::vector<double>> X;
    std::vector<double> y;
    X.reserve(n - kMonth);
    y.reserve(n - kMonth);
    for (std::size_t t = kMonth - 1; t + 1 < n; ++t) {
        X.push_back(regressors(z, t));
        y.push_back(z[t + 1]);
    }
    const OlsResult res = ols(X, y);

    const std::vector<double> last = regressors(z, n - 1);
    double fz = 0.0;
    for (std::size_t j = 0; j < 4; ++j) {
        fz += res.coef[j] * last[j];
    }

    // Commit only after every step succeeded.
    for (std::size_t j = 0; j < 4; ++j) {
        coef_[j] = res.coef[j];
        se_[j] = res.std_errors[j];
    }
    coef_[0] *= mean;
    se_[0] *= mean;
    forecast_ = fz * mean;
    fitted_ = true;
}

void HarModel::require_fitted(const char* where) const {
    if (!fitted_) {
        throw std::logic_error(std::string("HarModel::") + where + ": called before fit()");
    }
}

double HarModel::forecast() const {
    require_fitted("forecast");
    return forecast_;
}

std::string HarModel::name() const {
    return "har";
}

std::vector<std::pair<std::string, double>> HarModel::params() const {
    require_fitted("params");
    std::vector<std::pair<std::string, double>> out;
    for (std::size_t j = 0; j < 4; ++j) {
        out.emplace_back(kNames[j], coef_[j]);
    }
    return out;
}

std::vector<std::pair<std::string, double>> HarModel::std_errors() const {
    require_fitted("std_errors");
    std::vector<std::pair<std::string, double>> out;
    for (std::size_t j = 0; j < 4; ++j) {
        out.emplace_back(kNames[j], se_[j]);
    }
    return out;
}

}  // namespace vol
