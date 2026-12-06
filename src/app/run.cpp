#include "run.hpp"

#include <exception>
#include <memory>
#include <stdexcept>

#include "csv_snapshot.hpp"
#include "daily_rv.hpp"
#include "evaluation.hpp"
#include "har_model.hpp"
#include "naive_model.hpp"
#include "vol_model.hpp"

namespace vol {

bool is_valid_ticker(const std::string& ticker) {
    if (ticker.empty()) {
        return false;
    }
    for (char c : ticker) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

namespace {

TickerResult process_ticker(const RunConfig& config, const std::string& ticker) {
    TickerResult r;
    r.ticker = ticker;
    const auto candles = read_candle_snapshot(config.data_dir / (ticker + "_1m.csv"));
    DailyRvParams params;
    params.min_fill = config.min_fill;
    r.rv = compute_daily_rv(candles, params);

    std::vector<double> rv;
    rv.reserve(r.rv.days.size());
    for (const auto& d : r.rv.days) {
        rv.push_back(d.rv);
    }
    std::vector<std::unique_ptr<IVolModel>> models;
    models.push_back(std::make_unique<NaiveModel>());
    models.push_back(std::make_unique<HarModel>());
    r.forecasts = rolling_forecasts(rv, models, config.window);
    r.metrics = compute_metrics(r.forecasts, {"naive", "har"});
    return r;
}

}  // namespace

std::vector<TickerResult> run(const RunConfig& config) {
    if (config.tickers.empty()) {
        throw std::invalid_argument("run: no tickers");
    }
    for (const auto& t : config.tickers) {
        if (!is_valid_ticker(t)) {
            throw std::invalid_argument("run: invalid ticker name '" + t + "'");
        }
    }
    std::vector<TickerResult> results;
    for (const auto& t : config.tickers) {
        try {
            results.push_back(process_ticker(config, t));
        } catch (const std::exception& e) {
            throw std::runtime_error("ticker " + t + ": " + e.what());
        }
    }
    write_all(config.out_dir, results);
    return results;
}

}  // namespace vol
