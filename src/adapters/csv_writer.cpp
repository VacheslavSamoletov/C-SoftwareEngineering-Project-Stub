#include "csv_writer.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace vol {

namespace {

std::string format_date(const Date& d) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", d.year, d.month, d.day);
    return buf;
}

std::ofstream open_out(const std::filesystem::path& path) {
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        throw std::runtime_error(path.string() + ": cannot open for writing");
    }
    return f;
}

void close_out(std::ofstream& f, const std::filesystem::path& path) {
    f.close();
    if (!f) {
        throw std::runtime_error(path.string() + ": write failed");
    }
}

const ModelMetrics* find_naive(const TickerResult& r) {
    for (const auto& m : r.metrics) {
        if (m.model == "naive") {
            return &m;
        }
    }
    return nullptr;
}

double ratio(double x, double base) {
    return base > 0.0 ? x / base : std::nan("");
}

}  // namespace

std::string format_double(double x) {
    if (!std::isfinite(x)) {
        return {};
    }
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s << std::scientific << std::setprecision(10) << x;
    return s.str();
}

std::string csv_field(const std::string& s) {
    if (s.find_first_of(",\"\r\n") == std::string::npos) {
        return s;
    }
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') {
            out += '"';
        }
        out += c;
    }
    out += '"';
    return out;
}

void write_forecasts(const std::filesystem::path& path, const std::vector<TickerResult>& results) {
    auto f = open_out(path);
    f << "ticker,date,model,forecast_rv,actual_rv,forecast_vol_pct,actual_vol_pct,valid,reason\n";
    for (const auto& r : results) {
        for (const auto& rec : r.forecasts) {
            f << csv_field(r.ticker) << ',' << format_date(r.rv.days.at(rec.t).date) << ','
              << csv_field(rec.model) << ',' << format_double(rec.forecast) << ','
              << format_double(rec.actual) << ','
              << (rec.valid ? format_double(annualized_vol_pct(rec.forecast)) : std::string())
              << ',' << format_double(annualized_vol_pct(rec.actual)) << ','
              << (rec.valid ? '1' : '0') << ',' << csv_field(rec.reason) << '\n';
        }
    }
    close_out(f, path);
}

void write_metrics(const std::filesystem::path& path, const std::vector<TickerResult>& results) {
    auto f = open_out(path);
    f << "ticker,model,n_used,n_invalid,mse,qlike,mse_ratio_to_naive,qlike_ratio_to_naive\n";
    for (const auto& r : results) {
        const ModelMetrics* naive = find_naive(r);
        const double nan = std::nan("");
        for (const auto& m : r.metrics) {
            f << csv_field(r.ticker) << ',' << csv_field(m.model) << ',' << m.n_used << ','
              << m.n_invalid << ',' << format_double(m.mse) << ',' << format_double(m.qlike) << ','
              << format_double(naive ? ratio(m.mse, naive->mse) : nan) << ','
              << format_double(naive ? ratio(m.qlike, naive->qlike) : nan) << '\n';
        }
    }
    close_out(f, path);
}

void write_params(const std::filesystem::path& path, const std::vector<TickerResult>& results) {
    auto f = open_out(path);
    f << "ticker,date,model,param,value\n";
    for (const auto& r : results) {
        for (const auto& rec : r.forecasts) {
            const std::string date = format_date(r.rv.days.at(rec.t).date);
            for (const auto& [name, value] : rec.params) {
                f << csv_field(r.ticker) << ',' << date << ',' << csv_field(rec.model) << ','
                  << csv_field(name) << ',' << format_double(value) << '\n';
            }
        }
    }
    close_out(f, path);
}

void write_data_quality(const std::filesystem::path& path, const std::vector<TickerResult>& results) {
    auto f = open_out(path);
    f << "ticker,date,reason\n";
    for (const auto& r : results) {
        for (const auto& e : r.rv.excluded) {
            f << csv_field(r.ticker) << ',' << format_date(e.date) << ',' << to_string(e.reason)
              << '\n';
        }
    }
    close_out(f, path);
}

void write_all(const std::filesystem::path& out_dir, const std::vector<TickerResult>& results) {
    std::filesystem::create_directories(out_dir);
    write_forecasts(out_dir / "forecasts.csv", results);
    write_metrics(out_dir / "metrics.csv", results);
    write_params(out_dir / "params.csv", results);
    write_data_quality(out_dir / "data_quality.csv", results);
}

}  // namespace vol
