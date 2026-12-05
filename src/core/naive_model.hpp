/**
 * \file naive_model.hpp
 * \brief Naive RV forecast: tomorrow equals today.
 */

#pragma once

#include <optional>

#include "vol_model.hpp"

namespace vol {

/**
 * \brief Naive model: forecast for day t+1 is RV_t.
 */
class NaiveModel final : public IVolModel {
public:
    /**
     * \brief Remembers the last RV of the window.
     * \param rv RV window, oldest first.
     * \throws std::invalid_argument If rv is empty.
     */
    void fit(const std::vector<double>& rv) override;

    /**
     * \brief Last RV of the fitted window.
     * \return RV_t.
     * \throws std::logic_error If called before fit().
     */
    double forecast() const override;

    /**
     * \brief Model name.
     * \return "naive".
     */
    std::string name() const override;

    /**
     * \brief The naive model has no parameters.
     * \return Empty list.
     */
    std::vector<std::pair<std::string, double>> params() const override;

private:
    std::optional<double> last_;
};

}  // namespace vol
