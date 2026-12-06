/**
 * \file csv_writer.hpp
 * \brief Writing the output CSV files: forecasts, metrics, params, data quality.
 */

#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "daily_rv.hpp"
#include "evaluation.hpp"

namespace vol {

/**
 * \brief Everything computed for one ticker.
 */
struct TickerResult {
    std::string ticker;                     ///< Ticker, e.g. "SBER".
    DailyRvResult rv;                       ///< Accepted days and excluded dates.
    std::vector<ForecastRecord> forecasts;  ///< Rolling forecasts; ForecastRecord::t indexes rv.days.
    std::vector<ModelMetrics> metrics;      ///< Metrics per model; a "naive" row is the ratio base.
};

/**
 * \brief Formats a floating-point value for the output files.
 *
 * Classic locale, std::scientific, 10 digits after the point, so two runs on
 * the same data give byte-identical files.
 * \param x Value.
 * \return Formatted value; empty string if x is not finite.
 */
std::string format_double(double x);

/**
 * \brief Quotes a text field by RFC 4180 if it contains a comma, a quote or a line break.
 * \param s Field text.
 * \return The field, quoted with doubled inner quotes when needed.
 */
std::string csv_field(const std::string& s);

/**
 * \brief Writes forecasts.csv.
 *
 * Columns: ticker,date,model,forecast_rv,actual_rv,forecast_vol_pct,actual_vol_pct,valid,reason.
 * date is the forecast day T; vol_pct = 100 sqrt(252 RV); forecast_vol_pct is
 * empty for an invalid forecast; valid is 1 or 0.
 * \param path Output file.
 * \param results Results of all tickers.
 * \throws std::runtime_error If the file cannot be written; the message names the path.
 */
void write_forecasts(const std::filesystem::path& path, const std::vector<TickerResult>& results);

/**
 * \brief Writes metrics.csv.
 *
 * Columns: ticker,model,n_used,n_invalid,mse,qlike,mse_ratio_to_naive,qlike_ratio_to_naive.
 * Ratios are taken to the "naive" row of the same ticker; they are empty if
 * there is no such row or its metric is not positive.
 * \param path Output file.
 * \param results Results of all tickers.
 * \throws std::runtime_error If the file cannot be written; the message names the path.
 */
void write_metrics(const std::filesystem::path& path, const std::vector<TickerResult>& results);

/**
 * \brief Writes params.csv: ticker,date,model,param,value, one row per fitted parameter and day.
 * \param path Output file.
 * \param results Results of all tickers.
 * \throws std::runtime_error If the file cannot be written; the message names the path.
 */
void write_params(const std::filesystem::path& path, const std::vector<TickerResult>& results);

/**
 * \brief Writes data_quality.csv: ticker,date,reason, one row per excluded date.
 * \param path Output file.
 * \param results Results of all tickers.
 * \throws std::runtime_error If the file cannot be written; the message names the path.
 */
void write_data_quality(const std::filesystem::path& path, const std::vector<TickerResult>& results);

/**
 * \brief Creates out_dir if needed and writes all four files into it.
 * \param out_dir Output directory.
 * \param results Results of all tickers.
 * \throws std::runtime_error If a file cannot be written.
 * \throws std::filesystem::filesystem_error If the directory cannot be created.
 */
void write_all(const std::filesystem::path& out_dir, const std::vector<TickerResult>& results);

}  // namespace vol
