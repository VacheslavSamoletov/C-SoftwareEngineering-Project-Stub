/**
 * \file run.hpp
 * \brief The "run" scenario: CSV snapshot -> daily RV -> rolling forecasts -> output CSV files.
 */

#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "csv_writer.hpp"

namespace vol {

/**
 * \brief Settings of one run.
 */
struct RunConfig {
    std::filesystem::path data_dir;    ///< Directory with TICKER_1m.csv files.
    std::filesystem::path out_dir{"out"};  ///< Directory for the output CSV files.
    std::vector<std::string> tickers;  ///< Tickers to process, in output order.
    std::size_t window = 500;          ///< Rolling window length, trading days.
    double min_fill = 0.8;             ///< Minimal share of window minutes with a candle.
};

/**
 * \brief Checks that a ticker name is safe to put into a file name.
 * \param ticker Ticker name.
 * \return True if it is non-empty and has only letters, digits, '_' and '-'.
 */
bool is_valid_ticker(const std::string& ticker);

/**
 * \brief Runs the whole pipeline for all tickers and writes the four CSV files.
 *
 * For every ticker: read data_dir/TICKER_1m.csv, compute daily RV, run the
 * naive and HAR models on a rolling window, compute metrics. All tickers are
 * processed before anything is written, so an error leaves no partial output.
 * Prints nothing.
 *
 * \param config Run settings.
 * \return Results per ticker, in the order of config.tickers.
 * \throws std::invalid_argument If the ticker list is empty or a ticker name is invalid.
 * \throws std::runtime_error If a ticker cannot be read or processed
 *         ("ticker X: <reason>") or an output file cannot be written.
 */
std::vector<TickerResult> run(const RunConfig& config);

}  // namespace vol
