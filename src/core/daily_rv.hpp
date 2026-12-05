/**
 * \file daily_rv.hpp
 * \brief Trading-day cleaning and daily realized variance (RV).
 *
 * Rules follow AGENTS.md ("Trading day and window") and ADR-0001, ADR-0002:
 * the fixed continuous-trading window 10:00-18:40 Moscow time, a 5-minute
 * price grid of 105 points and 104 log returns per day.
 */

#pragma once

#include <cstddef>
#include <vector>

#include "candle.hpp"

namespace vol {

/**
 * \brief Parameters of day cleaning.
 */
struct DailyRvParams {
    /// Minimal share of the 520 window minutes that must have a candle, in (0, 1].
    double min_fill = 0.8;
};

/**
 * \brief Why a date was excluded from the RV series.
 *
 * Checks are applied in the order of the enumerators; the first failing
 * check gives the reason.
 */
enum class ExclusionReason {
    weekend,             ///< Saturday or Sunday.
    no_evening_session,  ///< No candle starting at 19:05 or later (holiday session).
    too_few_candles,     ///< Fewer than ceil(min_fill * 520) candles in the window.
    no_open_price,       ///< No candle in 10:00-10:04, so P(10:00) is undefined.
    invalid_price,       ///< A grid price is non-positive or not finite.
};

/**
 * \brief Machine-readable name of an exclusion reason.
 * \param reason Reason to name.
 * \return Lower-case identifier, e.g. "weekend" or "too_few_candles".
 */
const char* to_string(ExclusionReason reason);

/**
 * \brief Realized variance of one accepted trading day.
 */
struct DailyRv {
    Date date;          ///< Trading date.
    double rv = 0.0;    ///< Sum of 104 squared 5-minute log returns (variance units).
    int n_candles = 0;  ///< Number of minute candles in the window [10:00, 18:40).
};

/**
 * \brief Excluded date with the reason.
 */
struct ExcludedDay {
    Date date;               ///< Excluded date.
    ExclusionReason reason;  ///< First failed check.
};

/**
 * \brief Result of computing the daily RV series of one ticker.
 */
struct DailyRvResult {
    std::vector<DailyRv> days;          ///< Accepted days, ascending dates.
    std::vector<ExcludedDay> excluded;  ///< Excluded dates, ascending.
    std::size_t duplicates = 0;         ///< Dropped candles with a repeated (date, minute).
};

/**
 * \brief Number of days from 1970-01-01 to a date (proleptic Gregorian).
 *
 * Howard Hinnant's days_from_civil algorithm.
 * \param d Calendar date; it is not validated.
 * \return Days since 1970-01-01, negative for earlier dates.
 */
long long days_from_civil(const Date& d);

/**
 * \brief Day of week of a date.
 * \param d Calendar date.
 * \return 0 for Monday, 1 for Tuesday, ..., 6 for Sunday.
 */
int weekday(const Date& d);

/**
 * \brief Cleans minute candles of one ticker and computes daily RV.
 *
 * Candles may come in any order and may contain duplicates: equal
 * (date, minute) pairs keep the first candle in input order. For each date,
 * in this order: a weekend date, a date without an evening-session candle
 * (begin >= 19:05), a date with fewer than ceil(min_fill * 520) candles in
 * [10:00, 18:40), a date without a candle in [10:00, 10:05) and a date with
 * a non-positive or non-finite grid price are excluded. For other dates
 * P(10:00) is the open of the first window candle, P(tau) for
 * tau = 10:05, ..., 18:40 is the close of the last window candle with
 * begin < tau, and RV is the sum of 104 squared log returns.
 *
 * \param candles Minute candles of a single ticker.
 * \param params Cleaning parameters.
 * \return Accepted days, excluded dates and the number of dropped duplicates.
 * \throws std::invalid_argument If params.min_fill is not in (0, 1].
 */
DailyRvResult compute_daily_rv(std::vector<Candle> candles, const DailyRvParams& params = {});

/**
 * \brief Converts daily variance to annualized volatility in percent.
 * \param rv Daily variance, non-negative.
 * \return 100 * sqrt(252 * rv).
 */
double annualized_vol_pct(double rv);

}  // namespace vol
