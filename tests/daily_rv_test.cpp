#include "daily_rv.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using vol::Candle;
using vol::Date;
using vol::ExclusionReason;

namespace {

constexpr int kOpen = 10 * 60;       // 10:00
constexpr int kClose = 18 * 60 + 40;  // 18:40
constexpr int kEvening = 19 * 60 + 5;  // 19:05

constexpr Date kWed{2026, 12, 2};
constexpr Date kThu{2026, 12, 3};

Candle make_candle(Date d, int minute, double open, double close) {
    Candle c;
    c.date = d;
    c.minute = minute;
    c.open = open;
    c.close = close;
    c.high = std::max(open, close);
    c.low = std::min(open, close);
    c.volume = 1;
    c.value = close;
    return c;
}

// Flat candles at minutes [from, to).
void add_flat(std::vector<Candle>& out, Date d, int from, int to, double price) {
    for (int m = from; m < to; ++m) {
        out.push_back(make_candle(d, m, price, price));
    }
}

// Full window at a constant price plus one evening candle.
std::vector<Candle> flat_day(Date d, double price) {
    std::vector<Candle> out;
    add_flat(out, d, kOpen, kClose, price);
    out.push_back(make_candle(d, kEvening, price, price));
    return out;
}

}  // namespace

TEST(Calendar, WeekdayOfKnownDates) {
    EXPECT_EQ(vol::days_from_civil({1970, 1, 1}), 0);
    EXPECT_EQ(vol::weekday({1970, 1, 1}), 3);    // Thursday
    EXPECT_EQ(vol::weekday({1969, 12, 31}), 2);  // Wednesday, negative day count
    EXPECT_EQ(vol::weekday({2000, 2, 29}), 1);   // Tuesday, leap day
    EXPECT_EQ(vol::weekday({2026, 11, 4}), 2);   // Wednesday (holiday session)
    EXPECT_EQ(vol::weekday({2026, 12, 5}), 5);   // Saturday
    EXPECT_EQ(vol::weekday({2026, 12, 6}), 6);   // Sunday
}

TEST(AnnualizedVol, KnownValue) {
    // Daily variance 1/252 * 0.04 corresponds to 20 % a year.
    EXPECT_NEAR(vol::annualized_vol_pct(0.04 / 252.0), 20.0, 1e-12);
    EXPECT_EQ(vol::annualized_vol_pct(0.0), 0.0);
}

TEST(DailyRv, ConstantPriceGivesZero) {
    const auto res = vol::compute_daily_rv(flat_day(kWed, 100.0));
    ASSERT_EQ(res.days.size(), 1u);
    EXPECT_TRUE(res.excluded.empty());
    EXPECT_EQ(res.days[0].date, kWed);
    EXPECT_EQ(res.days[0].rv, 0.0);
    EXPECT_EQ(res.days[0].n_candles, 520);
    EXPECT_EQ(res.duplicates, 0u);
}

TEST(DailyRv, SingleStepGivesOneSquaredReturn) {
    std::vector<Candle> c;
    add_flat(c, kWed, kOpen, 12 * 60 + 2, 100.0);
    add_flat(c, kWed, 12 * 60 + 2, kClose, 101.0);
    c.push_back(make_candle(kWed, kEvening, 101.0, 101.0));
    const auto res = vol::compute_daily_rv(c);
    ASSERT_EQ(res.days.size(), 1u);
    const double r = std::log(101.0 / 100.0);
    EXPECT_NEAR(res.days[0].rv, r * r, 1e-15);
}

TEST(DailyRv, OpenPriceIsOpenOfFirstCandle) {
    // Open 99 of the 10:00 candle, then flat 100: one return ln(100/99).
    auto c = flat_day(kWed, 100.0);
    c[0].open = 99.0;
    const auto res = vol::compute_daily_rv(c);
    ASSERT_EQ(res.days.size(), 1u);
    const double r = std::log(100.0 / 99.0);
    EXPECT_NEAR(res.days[0].rv, r * r, 1e-15);
}

TEST(DailyRv, MissingMinutesUseLastCandleBeforeNode) {
    // Flat 100, the 12:00 candle closes at 102, no candles 12:01-12:09.
    // P(12:00) = 100, P(12:05) = P(12:10) = 102 (close of 12:00), P(12:15) = 100.
    std::vector<Candle> c;
    add_flat(c, kWed, kOpen, 12 * 60, 100.0);
    c.push_back(make_candle(kWed, 12 * 60, 100.0, 102.0));
    add_flat(c, kWed, 12 * 60 + 10, kClose, 100.0);
    c.push_back(make_candle(kWed, kEvening, 100.0, 100.0));
    const auto res = vol::compute_daily_rv(c);
    ASSERT_EQ(res.days.size(), 1u);
    EXPECT_EQ(res.days[0].n_candles, 520 - 9);
    const double r = std::log(102.0 / 100.0);
    EXPECT_NEAR(res.days[0].rv, 2.0 * r * r, 1e-15);
}
