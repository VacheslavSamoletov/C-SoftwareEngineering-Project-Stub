#include "csv_writer.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace {

std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

fs::path fresh_dir(const std::string& name) {
    const fs::path d = fs::temp_directory_path() / ("vol_csv_writer_test_" + name);
    fs::remove_all(d);
    return d;
}

// Two days of RV, one excluded date, a valid HAR forecast and an invalid naive one.
vol::TickerResult sample() {
    vol::TickerResult r;
    r.ticker = "SBER";
    r.rv.days = {{{2026, 3, 2}, 1e-4, 520}, {{2026, 3, 3}, 4e-4, 519}};
    r.rv.excluded = {{{2026, 3, 1}, vol::ExclusionReason::weekend}};
    const double nan = std::numeric_limits<double>::quiet_NaN();
    r.forecasts = {
        {1, "naive", nan, 4e-4, false, "fit failed: bad, \"x\"", {}},
        {1, "har", 2e-4, 4e-4, true, "", {{"b0", 0.5}, {"bd", -0.25}}},
    };
    r.metrics = {{"naive", 2e-8, 0.5, 10, 1}, {"har", 1e-8, 0.25, 10, 0}};
    return r;
}

}  // namespace

TEST(CsvWriter, FormatDouble) {
    EXPECT_EQ(vol::format_double(1e-4), "1.0000000000e-04");
    EXPECT_EQ(vol::format_double(-0.25), "-2.5000000000e-01");
    EXPECT_EQ(vol::format_double(std::nan("")), "");
    EXPECT_EQ(vol::format_double(std::numeric_limits<double>::infinity()), "");
}

TEST(CsvWriter, CsvFieldQuoting) {
    EXPECT_EQ(vol::csv_field("plain"), "plain");
    EXPECT_EQ(vol::csv_field(""), "");
    EXPECT_EQ(vol::csv_field("a,b"), "\"a,b\"");
    EXPECT_EQ(vol::csv_field("say \"hi\""), "\"say \"\"hi\"\"\"");
    EXPECT_EQ(vol::csv_field("two\nlines"), "\"two\nlines\"");
}

TEST(CsvWriter, WritesAllFilesExactly) {
    const fs::path dir = fresh_dir("all");
    vol::write_all(dir, {sample()});

    EXPECT_EQ(slurp(dir / "forecasts.csv"),
              "ticker,date,model,forecast_rv,actual_rv,forecast_vol_pct,actual_vol_pct,valid,reason\n"
              "SBER,2026-03-03,naive,,4.0000000000e-04,," +
                  vol::format_double(100.0 * std::sqrt(252.0 * 4e-4)) +
                  ",0,\"fit failed: bad, \"\"x\"\"\"\n"
                  "SBER,2026-03-03,har,2.0000000000e-04,4.0000000000e-04," +
                  vol::format_double(100.0 * std::sqrt(252.0 * 2e-4)) + "," +
                  vol::format_double(100.0 * std::sqrt(252.0 * 4e-4)) + ",1,\n");
    EXPECT_EQ(slurp(dir / "metrics.csv"),
              "ticker,model,n_used,n_invalid,mse,qlike,mse_ratio_to_naive,qlike_ratio_to_naive\n"
              "SBER,naive,10,1,2.0000000000e-08,5.0000000000e-01,1.0000000000e+00,1.0000000000e+00\n"
              "SBER,har,10,0,1.0000000000e-08,2.5000000000e-01,5.0000000000e-01,5.0000000000e-01\n");
    EXPECT_EQ(slurp(dir / "params.csv"),
              "ticker,date,model,param,value\n"
              "SBER,2026-03-03,har,b0,5.0000000000e-01\n"
              "SBER,2026-03-03,har,bd,-2.5000000000e-01\n");
    EXPECT_EQ(slurp(dir / "data_quality.csv"), "ticker,date,reason\nSBER,2026-03-01,weekend\n");
    fs::remove_all(dir);
}

TEST(CsvWriter, MissingNaiveOrEmptyMetricsGiveEmptyFields) {
    const fs::path dir = fresh_dir("empty");
    vol::TickerResult r;
    r.ticker = "GAZP";
    const double nan = std::numeric_limits<double>::quiet_NaN();
    r.metrics = {{"har", nan, nan, 0, 0}};
    vol::write_all(dir, {r});
    EXPECT_EQ(slurp(dir / "metrics.csv"),
              "ticker,model,n_used,n_invalid,mse,qlike,mse_ratio_to_naive,qlike_ratio_to_naive\n"
              "GAZP,har,0,0,,,,\n");
    fs::remove_all(dir);
}

TEST(CsvWriter, UnwritablePathThrowsWithPath) {
    const fs::path dir = fresh_dir("missing") / "no" / "such";
    try {
        vol::write_metrics(dir / "metrics.csv", {});
        FAIL() << "expected std::runtime_error";
    } catch (const std::runtime_error& e) {
        EXPECT_NE(std::string(e.what()).find("metrics.csv"), std::string::npos) << e.what();
    }
}
