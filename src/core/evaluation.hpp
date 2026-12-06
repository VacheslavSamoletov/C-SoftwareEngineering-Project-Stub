/**
 * \file evaluation.hpp
 * \brief Out-of-sample evaluation: rolling window, losses on variance, metrics.
 */

#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "vol_model.hpp"

namespace vol {

/**
 * \brief One forecast of one model for day T.
 */
struct ForecastRecord {
    std::size_t t = 0;      ///< Index of the forecast day in the RV series.
    std::string model;      ///< IVolModel::name() of the model.
    double forecast = 0.0;  ///< Forecast h in variance units; NaN if fit or forecast threw.
    double actual = 0.0;    ///< Realized RV of day T.
    bool valid = false;     ///< True if h is finite and > 0.
    /// Empty if valid; otherwise "fit failed: <what>", "non-finite forecast"
    /// or "non-positive forecast".
    std::string reason;
    /// IVolModel::params() after the fit on this step; empty if the fit failed.
    std::vector<std::pair<std::string, double>> params;
};

/**
 * \brief Out-of-sample metrics of one model.
 */
struct ModelMetrics {
    std::string model;           ///< Model name.
    double mse = 0.0;            ///< Mean MSE loss over common valid days; NaN if none.
    double qlike = 0.0;          ///< Mean QLIKE loss over common valid days; NaN if none.
    std::size_t n_used = 0;      ///< Number of common days with valid forecasts of all models.
    std::size_t n_invalid = 0;   ///< Number of invalid forecasts of this model over all days.
};

/**
 * \brief Squared error on variance.
 * \param rv Realized variance.
 * \param h Forecast of variance.
 * \return (rv - h)^2.
 */
double mse_loss(double rv, double h);

/**
 * \brief QLIKE loss on variance (Patton, 2011).
 * \param rv Realized variance, > 0.
 * \param h Forecast of variance, > 0.
 * \return rv/h - ln(rv/h) - 1; zero only at h = rv.
 * \throws std::domain_error If rv <= 0 or h <= 0 (or either is not finite).
 */
double qlike_loss(double rv, double h);

/**
 * \brief Rolling-window one-day-ahead forecasts.
 *
 * For every T = window, ..., n-1 each model is fitted on rv[T-window .. T-1]
 * and forecasts day T, so the forecast uses only days strictly before T.
 * An exception from fit() or forecast() makes this step invalid and the loop
 * continues.
 *
 * \param rv Daily RV series, oldest first; all values finite and > 0.
 * \param models Models to evaluate; they are refitted on every step.
 * \param window Window length in days.
 * \return Records ordered by T, then by the order of models; empty if n <= window.
 * \throws std::invalid_argument If window == 0, models is empty or contains
 *         nullptr, or rv has a non-finite or non-positive value.
 */
std::vector<ForecastRecord> rolling_forecasts(const std::vector<double>& rv,
                                              const std::vector<std::unique_ptr<IVolModel>>& models,
                                              std::size_t window = 500);

/**
 * \brief Mean losses per model over the days where all listed models are valid.
 *
 * Restricting to common days makes the comparison fair: every model is scored
 * on the same set of days. Records of models not in model_names are ignored.
 *
 * \param records Forecast records, e.g. from rolling_forecasts().
 * \param model_names Models to compare; the output follows this order.
 * \return One ModelMetrics per name.
 */
std::vector<ModelMetrics> compute_metrics(const std::vector<ForecastRecord>& records,
                                          const std::vector<std::string>& model_names);

}  // namespace vol
