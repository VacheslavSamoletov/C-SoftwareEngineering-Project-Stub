/**
 * \file vol_model.hpp
 * \brief Common interface of one-day-ahead RV forecasting models.
 */

#pragma once

#include <string>
#include <utility>
#include <vector>

namespace vol {

/**
 * \brief Model that is fitted on a window of daily RV and forecasts the next day.
 *
 * The evaluation scenario calls models only through this interface
 * (AGENTS.md, "Models"; ADR-0003).
 */
class IVolModel {
public:
    virtual ~IVolModel() = default;

    /**
     * \brief Fits the model on a window of daily RV.
     * \param rv RV values of the window, from the oldest day to the newest.
     * \throws std::invalid_argument If the window is not suitable for the model.
     */
    virtual void fit(const std::vector<double>& rv) = 0;

    /**
     * \brief Forecast of RV for the day after the last day of the window.
     * \return Forecast in variance units; it may be non-positive for some models.
     * \throws std::logic_error If called before a successful fit().
     */
    virtual double forecast() const = 0;

    /**
     * \brief Short machine-readable model name, e.g. "har".
     * \return Model name.
     */
    virtual std::string name() const = 0;

    /**
     * \brief Fitted parameters as (name, value) pairs.
     * \return Parameters in original units; empty for models without parameters.
     */
    virtual std::vector<std::pair<std::string, double>> params() const = 0;
};

}  // namespace vol
