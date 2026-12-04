/**
 * \file candle.hpp
 * \brief Minute candle and calendar date types.
 */

#pragma once

#include <cstdint>
#include <tuple>

/**
 * \brief Realized volatility forecasting core.
 */
namespace vol {

/**
 * \brief Calendar date (Moscow time).
 */
struct Date {
    int year = 0;   ///< Four-digit year, e.g. 2026.
    int month = 0;  ///< Month, 1..12.
    int day = 0;    ///< Day of month, 1..31.
};

/**
 * \brief Checks two dates for equality.
 * \param a First date.
 * \param b Second date.
 * \return True if year, month and day are all equal.
 */
inline bool operator==(const Date& a, const Date& b) {
    return std::tie(a.year, a.month, a.day) == std::tie(b.year, b.month, b.day);
}

/**
 * \brief Checks two dates for inequality.
 * \param a First date.
 * \param b Second date.
 * \return True if the dates differ.
 */
inline bool operator!=(const Date& a, const Date& b) { return !(a == b); }

/**
 * \brief Chronological order of dates.
 * \param a First date.
 * \param b Second date.
 * \return True if \p a is earlier than \p b.
 */
inline bool operator<(const Date& a, const Date& b) {
    return std::tie(a.year, a.month, a.day) < std::tie(b.year, b.month, b.day);
}

/**
 * \brief One-minute candle of a stock.
 *
 * Mirrors one row of the CSV snapshot made by tools/fetch_iss.py.
 */
struct Candle {
    Date date;                ///< Trading date, Moscow time.
    int minute = 0;           ///< Candle start, minutes since midnight (10:00 -> 600).
    double open = 0.0;        ///< First trade price.
    double high = 0.0;        ///< Highest trade price.
    double low = 0.0;         ///< Lowest trade price.
    double close = 0.0;       ///< Last trade price.
    std::int64_t volume = 0;  ///< Traded quantity, shares.
    double value = 0.0;       ///< Turnover, RUB.
};

}  // namespace vol
