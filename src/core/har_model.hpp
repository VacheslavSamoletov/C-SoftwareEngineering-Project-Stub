/**
 * \file har_model.hpp
 * \brief HAR model of daily RV (Corsi, 2009) in levels, fitted by OLS.
 */

#pragma once

#include <array>
#include <cstddef>

#include "vol_model.hpp"

namespace vol {

/**
 * \brief HAR: RV_{t+1} = b0 + bd RV_t + bw mean(RV_{t-4..t}) + bm mean(RV_{t-21..t}) + e.
 *
 * Observations start at the first day with 22 RV values (t >= 21) and end at
 * the day before the last one. Before OLS the window is divided by its mean,
 * because X'X is badly conditioned for RV of order 1e-4; b0 and the forecast
 * are scaled back, the slopes do not depend on the scale.
 */
class HarModel final : public IVolModel {
public:
    /// Minimal window length: 22 values for the first row plus 10 regression rows.
    static constexpr std::size_t kMinObservations = 32;

    /**
     * \brief Estimates the coefficients and the forecast for the next day.
     *
     * On failure the model keeps its previous state.
     * \param rv RV window, oldest first.
     * \throws std::invalid_argument If rv has fewer than kMinObservations values
     *         or its mean is not positive and finite.
     * \throws std::runtime_error If the regressors are collinear (see ols()).
     */
    void fit(const std::vector<double>& rv) override;

    /**
     * \brief Forecast for the day after the window, from the last 22 values.
     * \return b0 + bd RV_t + bw mean5 + bm mean22, original units; may be <= 0.
     * \throws std::logic_error If called before a successful fit().
     */
    double forecast() const override;

    /**
     * \brief Model name.
     * \return "har".
     */
    std::string name() const override;

    /**
     * \brief Estimated coefficients in original units.
     * \return Pairs b0, bd, bw, bm.
     * \throws std::logic_error If called before a successful fit().
     */
    std::vector<std::pair<std::string, double>> params() const override;

    /**
     * \brief OLS standard errors of the coefficients in original units.
     * \return Pairs b0, bd, bw, bm.
     * \throws std::logic_error If called before a successful fit().
     */
    std::vector<std::pair<std::string, double>> std_errors() const;

private:
    void require_fitted(const char* where) const;

    bool fitted_ = false;
    std::array<double, 4> coef_{};
    std::array<double, 4> se_{};
    double forecast_ = 0.0;
};

}  // namespace vol
