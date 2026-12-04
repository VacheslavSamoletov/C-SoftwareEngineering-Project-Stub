/**
 * \file csv_snapshot.hpp
 * \brief Reading the CSV snapshot of minute candles.
 */

#pragma once

#include <filesystem>
#include <vector>

#include "candle.hpp"

namespace vol {

/**
 * \brief Reads a CSV snapshot of minute candles made by tools/fetch_iss.py.
 *
 * The header must contain the columns begin, open, high, low, close, volume
 * and value; they are found by name, in any order, extra columns are ignored.
 * \c begin must be exactly "YYYY-MM-DD hh:mm:ss" with seconds equal to 00.
 * Numbers are parsed strictly: the whole field must be a finite number.
 * Line endings \\n and \\r\\n are accepted; empty lines are allowed only at
 * the end of the file. Rows are returned in file order: no sorting,
 * deduplication or trading-window filtering is done here.
 *
 * \param path Path to the CSV file.
 * \return Candles in file order; empty if the file has only the header.
 * \throws std::runtime_error If the file cannot be opened, is empty, lacks
 *         a required column (the message names it) or has a malformed row.
 *         The message has the form "<path>:<line>: <reason>", where line 1
 *         is the header.
 */
std::vector<Candle> read_candle_snapshot(const std::filesystem::path& path);

}  // namespace vol
