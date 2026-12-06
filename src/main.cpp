/**
 * \file main.cpp
 * \brief Command line: argument parsing and assembly of the "run" scenario.
 */

#include <cmath>
#include <cstdio>
#include <exception>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "daily_rv.hpp"
#include "run.hpp"

namespace {

constexpr int kExitRunError = 1;
constexpr int kExitUsage = 2;

const char* const kHelp =
    "Daily realized volatility of MOEX stocks: HAR vs naive one-day-ahead forecasts.\n"
    "\n"
    "Usage:\n"
    "  main run --data DIR --tickers T1 [T2 ...] [--window N] [--min-fill X] [--out DIR]\n"
    "  main run --help\n"
    "  main --help\n"
    "\n"
    "Options:\n"
    "  --data DIR      directory with TICKER_1m.csv snapshots (required)\n"
    "  --tickers ...   one or more tickers, e.g. SBER GAZP (required)\n"
    "  --window N      rolling window, trading days, integer >= 1 (default 500)\n"
    "  --min-fill X    minimal share of the 520 window minutes with a candle, (0, 1] (default 0.8)\n"
    "  --out DIR       output directory (default out)\n"
    "\n"
    "Output: forecasts.csv, metrics.csv, params.csv, data_quality.csv in --out.\n"
    "Exit codes: 0 success, 1 run error, 2 invalid arguments.\n";

const char* const kRunHelp =
    "Usage: main run --data DIR --tickers T1 [T2 ...] [--window N] [--min-fill X] [--out DIR]\n"
    "\n"
    "Reads DIR/TICKER_1m.csv for every ticker, computes daily realized variance in the\n"
    "10:00-18:40 window, forecasts it one day ahead with the naive and HAR models on a\n"
    "rolling window and writes the results to --out.\n"
    "\n"
    "Options:\n"
    "  --data DIR      directory with TICKER_1m.csv snapshots (required)\n"
    "  --tickers ...   one or more tickers, e.g. SBER GAZP (required)\n"
    "  --window N      rolling window, trading days, integer >= 1 (default 500)\n"
    "  --min-fill X    minimal share of the 520 window minutes with a candle, (0, 1] (default 0.8)\n"
    "  --out DIR       output directory (default out)\n"
    "  -h, --help      show this help\n"
    "\n"
    "Files: forecasts.csv, metrics.csv, params.csv, data_quality.csv.\n"
    "If any ticker fails, nothing is written and the exit code is 1.\n";

struct UsageError {
    std::string message;
};

bool parse_size(const std::string& s, std::size_t& out) {
    if (s.empty() || s[0] == '-' || s[0] == '+') {
        return false;
    }
    try {
        std::size_t pos = 0;
        const unsigned long long v = std::stoull(s, &pos);
        out = static_cast<std::size_t>(v);
        return pos == s.size();
    } catch (const std::exception&) {
        return false;
    }
}

bool parse_double(const std::string& s, double& out) {
    try {
        std::size_t pos = 0;
        out = std::stod(s, &pos);
        return pos == s.size() && std::isfinite(out);
    } catch (const std::exception&) {
        return false;
    }
}

vol::RunConfig parse_run(const std::vector<std::string>& args) {
    vol::RunConfig cfg;
    bool has_data = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& opt = args[i];
        auto value = [&]() -> const std::string& {
            if (i + 1 >= args.size() || args[i + 1].rfind("--", 0) == 0) {
                throw UsageError{"option " + opt + " needs a value"};
            }
            return args[++i];
        };
        if (opt == "--data") {
            cfg.data_dir = value();
            has_data = true;
        } else if (opt == "--out") {
            cfg.out_dir = value();
        } else if (opt == "--window") {
            const std::string& v = value();
            if (!parse_size(v, cfg.window) || cfg.window < 1) {
                throw UsageError{"--window must be an integer >= 1, got '" + v + "'"};
            }
        } else if (opt == "--min-fill") {
            const std::string& v = value();
            if (!parse_double(v, cfg.min_fill) || !(cfg.min_fill > 0.0 && cfg.min_fill <= 1.0)) {
                throw UsageError{"--min-fill must be a number in (0, 1], got '" + v + "'"};
            }
        } else if (opt == "--tickers") {
            while (i + 1 < args.size() && args[i + 1].rfind("--", 0) != 0) {
                const std::string& t = args[++i];
                if (!vol::is_valid_ticker(t)) {
                    throw UsageError{"invalid ticker '" + t + "' (letters, digits, '_', '-')"};
                }
                cfg.tickers.push_back(t);
            }
            if (cfg.tickers.empty()) {
                throw UsageError{"--tickers needs at least one ticker"};
            }
        } else {
            throw UsageError{"unknown option '" + opt + "'"};
        }
    }
    if (!has_data) {
        throw UsageError{"--data is required"};
    }
    if (cfg.tickers.empty()) {
        throw UsageError{"--tickers is required"};
    }
    return cfg;
}

std::string num(double x, const char* fmt) {
    if (!std::isfinite(x)) {
        return "n/a";
    }
    char buf[64];
    std::snprintf(buf, sizeof buf, fmt, x);
    return buf;
}

void print_summary(const std::vector<vol::TickerResult>& results, const vol::RunConfig& cfg) {
    for (const auto& r : results) {
        std::map<std::string, std::size_t> by_reason;
        for (const auto& e : r.rv.excluded) {
            ++by_reason[vol::to_string(e.reason)];
        }
        std::cout << r.ticker << ": RV days " << r.rv.days.size() << ", excluded "
                  << r.rv.excluded.size();
        const char* sep = " (";
        for (const auto& [reason, n] : by_reason) {
            std::cout << sep << reason << '=' << n;
            sep = ", ";
        }
        std::cout << (by_reason.empty() ? "" : ")") << ", forecasts per model "
                  << (r.metrics.empty() ? 0 : r.forecasts.size() / r.metrics.size()) << '\n';

        const vol::ModelMetrics* naive = nullptr;
        const vol::ModelMetrics* har = nullptr;
        for (const auto& m : r.metrics) {
            std::cout << "  " << m.model << ": used " << m.n_used << ", invalid " << m.n_invalid
                      << ", MSE " << num(m.mse, "%.4e") << ", QLIKE " << num(m.qlike, "%.4f")
                      << '\n';
            if (m.model == "naive") naive = &m;
            if (m.model == "har") har = &m;
        }
        if (naive && har) {
            std::cout << "  HAR/naive: MSE " << num(har->mse / naive->mse, "%.3f") << ", QLIKE "
                      << num(har->qlike / naive->qlike, "%.3f") << '\n';
        }
    }
    std::cout << "Files written to " << cfg.out_dir.string() << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty() || args[0] == "--help" || args[0] == "-h") {
        std::cout << kHelp;
        return 0;
    }
    vol::RunConfig cfg;
    try {
        if (args[0] != "run") {
            throw UsageError{"unknown command '" + args[0] + "'"};
        }
        for (std::size_t i = 1; i < args.size(); ++i) {
            if (args[i] == "--help" || args[i] == "-h") {
                std::cout << kRunHelp;
                return 0;
            }
        }
        cfg = parse_run({args.begin() + 1, args.end()});
    } catch (const UsageError& e) {
        std::cerr << "error: " << e.message << "\nSee 'main --help'.\n";
        return kExitUsage;
    }
    try {
        const auto results = vol::run(cfg);
        print_summary(results, cfg);
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return kExitRunError;
    }
    return 0;
}
