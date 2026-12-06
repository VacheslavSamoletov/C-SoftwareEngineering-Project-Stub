#include "daily_rv.hpp"
#include "gbm.hpp"
#include "run.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int kCalendarDays = 120;
const vol::Date kStart{2026, 1, 5};      // Monday
const vol::Date kHoliday{2026, 2, 24};   // Tuesday, holiday-style session until 18:59
const vol::Date kSaturday{2026, 1, 17};  // weekend session
const vol::Date kSunday{2026, 3, 1};     // weekend session

vol::Date next_day(vol::Date d) {
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};  // 2026
    if (++d.day > kDays[d.month - 1]) {
        d.day = 1;
        if (++d.month > 12) {
            d.month = 1;
            ++d.year;
        }
    }
    return d;
}

std::string date_str(const vol::Date& d) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", d.year, d.month, d.day);
    return buf;
}

// Writes candles begin at minutes [from, to) of day d along a GBM path, then
// optionally one evening candle at 19:05.
void write_day(std::ostream& out, const vol::Date& d, int from, int to, bool evening,
               std::uint64_t seed) {
    const auto n = static_cast<std::size_t>(to - from);
    const auto path = mc::generate_gbm_path(100.0, 0.0, 0.3, 1.0 / 252.0, n, seed);
    auto row = [&](int minute, double open, double close) {
        char begin[32];
        std::snprintf(begin, sizeof begin, "%s %02d:%02d:00", date_str(d).c_str(), minute / 60,
                      minute % 60);
        out << begin << ',' << open << ',' << std::max(open, close) << ','
            << std::min(open, close) << ',' << close << ",10," << 10 * close << '\n';
    };
    for (std::size_t i = 0; i < n; ++i) {
        row(from + static_cast<int>(i), path[i], path[i + 1]);
    }
    if (evening) {
        row(19 * 60 + 5, path.back(), path.back());
    }
}

// Synthetic snapshot: ~85 regular weekdays, one holiday, two weekend sessions.
// Returns the number of regular weekdays (= RV days).
std::size_t write_snapshot(const fs::path& file) {
    std::ofstream out(file, std::ios::binary);
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(6);
    out << "begin,open,high,low,close,volume,value\n";
    std::size_t regular = 0;
    vol::Date d = kStart;
    for (int i = 0; i < kCalendarDays; ++i, d = next_day(d)) {
        const auto seed = static_cast<std::uint64_t>(1000 + i);
        if (d == kSaturday || d == kSunday) {
            write_day(out, d, 10 * 60, 18 * 60, false, seed);
        } else if (d == kHoliday) {
            write_day(out, d, 10 * 60, 19 * 60, false, seed);
        } else if (vol::weekday(d) < 5) {
            write_day(out, d, 10 * 60, 18 * 60 + 40, true, seed);
            ++regular;
        }
    }
    return regular;
}

std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

std::vector<std::string> lines(const fs::path& p) {
    std::istringstream s(slurp(p));
    std::vector<std::string> out;
    for (std::string l; std::getline(s, l);) {
        out.push_back(l);
    }
    return out;
}

class RunScenario : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = fs::temp_directory_path() /
               ("vol_run_test_" +
                std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        fs::remove_all(dir_);
        fs::create_directories(dir_ / "data");
        regular_days_ = write_snapshot(dir_ / "data" / "SYN_1m.csv");
    }
    void TearDown() override { fs::remove_all(dir_); }

    vol::RunConfig config(const std::string& out) const {
        vol::RunConfig c;
        c.data_dir = dir_ / "data";
        c.out_dir = dir_ / out;
        c.tickers = {"SYN"};
        c.window = 40;
        return c;
    }

    fs::path dir_;
    std::size_t regular_days_ = 0;
};

const char* const kFiles[] = {"forecasts.csv", "metrics.csv", "params.csv", "data_quality.csv"};

}  // namespace

TEST_F(RunScenario, WritesAllFilesWithExpectedContent) {
    const auto cfg = config("out");
    const auto results = vol::run(cfg);
    ASSERT_EQ(results.size(), 1u);
    ASSERT_EQ(results[0].rv.days.size(), regular_days_);
    ASSERT_GT(regular_days_, 80u);

    for (const char* f : kFiles) {
        ASSERT_TRUE(fs::exists(cfg.out_dir / f)) << f;
    }
    const auto fc = lines(cfg.out_dir / "forecasts.csv");
    const auto mt = lines(cfg.out_dir / "metrics.csv");
    const auto pr = lines(cfg.out_dir / "params.csv");
    const auto dq = lines(cfg.out_dir / "data_quality.csv");
    EXPECT_EQ(fc.at(0),
              "ticker,date,model,forecast_rv,actual_rv,forecast_vol_pct,actual_vol_pct,valid,reason");
    EXPECT_EQ(mt.at(0),
              "ticker,model,n_used,n_invalid,mse,qlike,mse_ratio_to_naive,qlike_ratio_to_naive");
    EXPECT_EQ(pr.at(0), "ticker,date,model,param,value");
    EXPECT_EQ(dq.at(0), "ticker,date,reason");

    EXPECT_EQ(fc.size(), 1 + 2 * (regular_days_ - cfg.window));
    EXPECT_EQ(pr.size(), 1 + 4 * (regular_days_ - cfg.window));  // HAR: 4 params per day

    ASSERT_EQ(mt.size(), 3u);
    EXPECT_EQ(mt[1].rfind("SYN,naive,", 0), 0u) << mt[1];
    EXPECT_EQ(mt[2].rfind("SYN,har,", 0), 0u) << mt[2];
    EXPECT_NE(mt[1].find(",1.0000000000e+00,1.0000000000e+00"), std::string::npos) << mt[1];

    ASSERT_EQ(dq.size(), 4u);
    EXPECT_NE(std::find(dq.begin(), dq.end(), "SYN," + date_str(kHoliday) + ",no_evening_session"),
              dq.end());
    EXPECT_NE(std::find(dq.begin(), dq.end(), "SYN," + date_str(kSaturday) + ",weekend"), dq.end());
    EXPECT_NE(std::find(dq.begin(), dq.end(), "SYN," + date_str(kSunday) + ",weekend"), dq.end());
}

TEST_F(RunScenario, TwoRunsGiveByteIdenticalFiles) {
    vol::run(config("out1"));
    vol::run(config("out2"));
    for (const char* f : kFiles) {
        const std::string a = slurp(dir_ / "out1" / f);
        EXPECT_FALSE(a.empty()) << f;
        EXPECT_EQ(a, slurp(dir_ / "out2" / f)) << f;
    }
}

TEST_F(RunScenario, MissingTickerFailsWithoutOutput) {
    auto cfg = config("out");
    cfg.tickers = {"SYN", "NOPE"};
    try {
        vol::run(cfg);
        FAIL() << "expected std::runtime_error";
    } catch (const std::runtime_error& e) {
        const std::string msg = e.what();
        EXPECT_NE(msg.find("ticker NOPE"), std::string::npos) << msg;
        EXPECT_NE(msg.find("NOPE_1m.csv"), std::string::npos) << msg;
    }
    EXPECT_FALSE(fs::exists(cfg.out_dir));
}

TEST_F(RunScenario, InvalidTickerNameRejected) {
    auto cfg = config("out");
    cfg.tickers = {"../SYN"};
    EXPECT_THROW(vol::run(cfg), std::invalid_argument);
    EXPECT_FALSE(vol::is_valid_ticker(""));
    EXPECT_TRUE(vol::is_valid_ticker("SBER"));
}
