#include "evaluation.hpp"

#include <cmath>
#include <exception>
#include <limits>
#include <map>
#include <stdexcept>

namespace vol {

double mse_loss(double rv, double h) {
    const double e = rv - h;
    return e * e;
}

double qlike_loss(double rv, double h) {
    if (!(std::isfinite(rv) && rv > 0.0 && std::isfinite(h) && h > 0.0)) {
        throw std::domain_error("qlike_loss: rv and h must be finite and positive");
    }
    const double ratio = rv / h;
    return ratio - std::log(ratio) - 1.0;
}

std::vector<ForecastRecord> rolling_forecasts(const std::vector<double>& rv,
                                              const std::vector<std::unique_ptr<IVolModel>>& models,
                                              std::size_t window) {
    if (window == 0) {
        throw std::invalid_argument("rolling_forecasts: window must be >= 1");
    }
    if (models.empty()) {
        throw std::invalid_argument("rolling_forecasts: no models");
    }
    for (const auto& m : models) {
        if (!m) {
            throw std::invalid_argument("rolling_forecasts: null model");
        }
    }
    for (std::size_t i = 0; i < rv.size(); ++i) {
        if (!(std::isfinite(rv[i]) && rv[i] > 0.0)) {
            throw std::invalid_argument("rolling_forecasts: RV at index " + std::to_string(i) +
                                        " is not finite and positive");
        }
    }

    std::vector<ForecastRecord> out;
    if (rv.size() <= window) {
        return out;
    }
    out.reserve((rv.size() - window) * models.size());
    for (std::size_t t = window; t < rv.size(); ++t) {
        // Days strictly before t only.
        const std::vector<double> win(rv.begin() + static_cast<std::ptrdiff_t>(t - window),
                                      rv.begin() + static_cast<std::ptrdiff_t>(t));
        for (const auto& m : models) {
            ForecastRecord r;
            r.t = t;
            r.model = m->name();
            r.actual = rv[t];
            try {
                m->fit(win);
                r.forecast = m->forecast();
                r.params = m->params();
            } catch (const std::exception& e) {
                r.forecast = std::numeric_limits<double>::quiet_NaN();
                r.params.clear();
                r.reason = std::string("fit failed: ") + e.what();
                out.push_back(std::move(r));
                continue;
            }
            if (!std::isfinite(r.forecast)) {
                r.reason = "non-finite forecast";
            } else if (r.forecast <= 0.0) {
                r.reason = "non-positive forecast";
            } else {
                r.valid = true;
            }
            out.push_back(std::move(r));
        }
    }
    return out;
}

std::vector<ModelMetrics> compute_metrics(const std::vector<ForecastRecord>& records,
                                          const std::vector<std::string>& model_names) {
    std::vector<ModelMetrics> out(model_names.size());
    std::map<std::string, std::size_t> index;
    for (std::size_t k = 0; k < model_names.size(); ++k) {
        out[k].model = model_names[k];
        index[model_names[k]] = k;
    }

    // Per day: the valid record of each listed model (nullptr if missing or invalid).
    std::map<std::size_t, std::vector<const ForecastRecord*>> by_day;
    for (const auto& r : records) {
        const auto it = index.find(r.model);
        if (it == index.end()) {
            continue;
        }
        auto& slot = by_day[r.t];
        slot.resize(model_names.size(), nullptr);
        if (r.valid) {
            slot[it->second] = &r;
        } else {
            ++out[it->second].n_invalid;
        }
    }

    std::vector<double> sum_mse(model_names.size(), 0.0);
    std::vector<double> sum_qlike(model_names.size(), 0.0);
    std::size_t n_common = 0;
    for (const auto& [t, slot] : by_day) {
        bool all_valid = true;
        for (const ForecastRecord* r : slot) {
            all_valid = all_valid && r != nullptr;
        }
        if (!all_valid) {
            continue;
        }
        ++n_common;
        for (std::size_t k = 0; k < slot.size(); ++k) {
            sum_mse[k] += mse_loss(slot[k]->actual, slot[k]->forecast);
            sum_qlike[k] += qlike_loss(slot[k]->actual, slot[k]->forecast);
        }
    }

    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (std::size_t k = 0; k < out.size(); ++k) {
        out[k].n_used = n_common;
        out[k].mse = n_common > 0 ? sum_mse[k] / static_cast<double>(n_common) : nan;
        out[k].qlike = n_common > 0 ? sum_qlike[k] / static_cast<double>(n_common) : nan;
    }
    return out;
}

}  // namespace vol
