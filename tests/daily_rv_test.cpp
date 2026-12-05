#include "daily_rv.hpp"
#include "gbm.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <stdexcept>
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

// ---- Day filters ------------------------------------------------------------

namespace {

void expect_excluded(const std::vector<Candle>& c, Date d, ExclusionReason reason) {
    const auto res = vol::compute_daily_rv(c);
    EXPECT_TRUE(res.days.empty());
    ASSERT_EQ(res.excluded.size(), 1u);
    EXPECT_EQ(res.excluded[0].date, d);
    EXPECT_EQ(res.excluded[0].reason, reason) << vol::to_string(res.excluded[0].reason);
}

}  // namespace

TEST(DailyRvFilters, WeekendIsExcluded) {
    const Date sat{2026, 12, 5};
    expect_excluded(flat_day(sat, 100.0), sat, ExclusionReason::weekend);
}

TEST(DailyRvFilters, WeekdayWithoutEveningSessionIsExcluded) {
    std::vector<Candle> c;
    add_flat(c, kWed, kOpen, kClose, 100.0);
    expect_excluded(c, kWed, ExclusionReason::no_evening_session);
}

TEST(DailyRvFilters, HolidaySessionIsExcluded) {
    // 04.11.2026: weekend-style session, 541 candles 09:59-18:59.
    const Date holiday{2026, 11, 4};
    std::vector<Candle> c;
    add_flat(c, holiday, 9 * 60 + 59, 19 * 60, 100.0);
    ASSERT_EQ(c.size(), 541u);
    expect_excluded(c, holiday, ExclusionReason::no_evening_session);
}

TEST(DailyRvFilters, FillThresholdBoundary) {
    // ceil(0.8 * 520) = 416 candles are required.
    std::vector<Candle> few;
    add_flat(few, kWed, kOpen, kOpen + 415, 100.0);
    few.push_back(make_candle(kWed, kEvening, 100.0, 100.0));
    expect_excluded(few, kWed, ExclusionReason::too_few_candles);

    std::vector<Candle> enough;
    add_flat(enough, kWed, kOpen, kOpen + 416, 100.0);
    enough.push_back(make_candle(kWed, kEvening, 100.0, 100.0));
    const auto res = vol::compute_daily_rv(enough);
    ASSERT_EQ(res.days.size(), 1u);
    EXPECT_EQ(res.days[0].n_candles, 416);
}

TEST(DailyRvFilters, NoCandleBefore1005IsExcluded) {
    std::vector<Candle> c;
    add_flat(c, kWed, 9 * 60, kOpen, 100.0);  // morning candles do not count
    add_flat(c, kWed, kOpen + 5, kClose, 100.0);
    c.push_back(make_candle(kWed, kEvening, 100.0, 100.0));
    expect_excluded(c, kWed, ExclusionReason::no_open_price);
}

TEST(DailyRvFilters, BadGridPriceExcludesOnlyThatDay) {
    // The 13:24 candle closes at 0, so P(13:25) is invalid; Thursday is fine.
    auto c = flat_day(kWed, 100.0);
    for (auto& x : c) {
        if (x.minute == 13 * 60 + 24) {
            x.close = 0.0;
        }
    }
    auto thu = flat_day(kThu, 100.0);
    c.insert(c.end(), thu.begin(), thu.end());
    const auto res = vol::compute_daily_rv(c);
    ASSERT_EQ(res.excluded.size(), 1u);
    EXPECT_EQ(res.excluded[0].date, kWed);
    EXPECT_EQ(res.excluded[0].reason, ExclusionReason::invalid_price);
    ASSERT_EQ(res.days.size(), 1u);
    EXPECT_EQ(res.days[0].date, kThu);

    auto nan_open = flat_day(kWed, 100.0);
    nan_open[0].open = std::nan("");
    expect_excluded(nan_open, kWed, ExclusionReason::invalid_price);
}

TEST(DailyRvFilters, InvalidMinFillThrows) {
    const auto c = flat_day(kWed, 100.0);
    EXPECT_THROW(vol::compute_daily_rv(c, {0.0}), std::invalid_argument);
    EXPECT_THROW(vol::compute_daily_rv(c, {1.5}), std::invalid_argument);
    EXPECT_THROW(vol::compute_daily_rv(c, {std::nan("")}), std::invalid_argument);
    EXPECT_NO_THROW(vol::compute_daily_rv(c, {1.0}));
}

TEST(DailyRvFilters, ReasonNames) {
    EXPECT_STREQ(vol::to_string(ExclusionReason::weekend), "weekend");
    EXPECT_STREQ(vol::to_string(ExclusionReason::no_evening_session), "no_evening_session");
    EXPECT_STREQ(vol::to_string(ExclusionReason::too_few_candles), "too_few_candles");
    EXPECT_STREQ(vol::to_string(ExclusionReason::no_open_price), "no_open_price");
    EXPECT_STREQ(vol::to_string(ExclusionReason::invalid_price), "invalid_price");
}

// ---- Input order, duplicates, out-of-window candles -------------------------

namespace {

// Two weekdays with a wiggly price, so RV is non-trivial.
std::vector<Candle> wiggly_days() {
    std::vector<Candle> out;
    for (const Date d : {kWed, kThu}) {
        double prev = 100.0;
        for (int m = kOpen; m < kClose; ++m) {
            const double p = 100.0 + std::sin(0.37 * m) + (d == kThu ? 0.5 : 0.0);
            out.push_back(make_candle(d, m, prev, p));
            prev = p;
        }
        out.push_back(make_candle(d, kEvening, prev, prev));
    }
    return out;
}

}  // namespace

TEST(DailyRvInput, ShuffledWithDuplicatesMatchesClean) {
    const auto clean = wiggly_days();
    const auto expected = vol::compute_daily_rv(clean);
    ASSERT_EQ(expected.days.size(), 2u);

    auto dirty = clean;
    std::mt19937_64 rng(7);
    std::shuffle(dirty.begin(), dirty.end(), rng);
    // Duplicates come after the originals and carry other prices: they must be dropped.
    for (std::size_t i = 0; i < 10; ++i) {
        Candle dup = clean[i * 50];
        dup.open *= 1.5;
        dup.close *= 1.5;
        dirty.push_back(dup);
    }
    const auto res = vol::compute_daily_rv(dirty);
    EXPECT_EQ(res.duplicates, 10u);
    ASSERT_EQ(res.days.size(), expected.days.size());
    for (std::size_t i = 0; i < res.days.size(); ++i) {
        EXPECT_EQ(res.days[i].date, expected.days[i].date);
        EXPECT_EQ(res.days[i].rv, expected.days[i].rv);
        EXPECT_EQ(res.days[i].n_candles, expected.days[i].n_candles);
    }
}

TEST(DailyRvInput, CandlesOutsideWindowDoNotMatter) {
    const auto base = vol::compute_daily_rv(wiggly_days());

    auto c = wiggly_days();
    for (const Date d : {kWed, kThu}) {
        for (int m = 7 * 60; m < kOpen; ++m) {
            c.push_back(make_candle(d, m, 1e6, 0.0));  // morning session
        }
        for (int m = kClose; m < 19 * 60; ++m) {
            c.push_back(make_candle(d, m, 1.0, 1e6));  // after 18:40, closing auction
        }
        for (int m = kEvening + 1; m < 23 * 60 + 50; ++m) {
            c.push_back(make_candle(d, m, 0.0, 1e-6));  // evening session
        }
    }
    const auto res = vol::compute_daily_rv(c);
    ASSERT_EQ(res.days.size(), base.days.size());
    for (std::size_t i = 0; i < res.days.size(); ++i) {
        EXPECT_EQ(res.days[i].rv, base.days[i].rv);
        EXPECT_EQ(res.days[i].n_candles, 520);
    }
}

// ---- Known answer on GBM ----------------------------------------------------

namespace {

Date next_day(Date d) {
    static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (d.year % 4 == 0 && d.year % 100 != 0) || d.year % 400 == 0;
    const int len = (d.month == 2 && leap) ? 29 : kDays[d.month - 1];
    if (++d.day > len) {
        d.day = 1;
        if (++d.month > 12) {
            d.month = 1;
            ++d.year;
        }
    }
    return d;
}

Date next_weekday(Date d) {
    do {
        d = next_day(d);
    } while (vol::weekday(d) >= 5);
    return d;
}

}  // namespace

TEST(DailyRvGbm, MeanRvMatchesSigmaSquaredT) {
    constexpr int kDaysCount = 200;
    constexpr double kSigma = 0.3;
    constexpr double kT = 1.0 / 252.0;  // window length in generator time units (years)
    constexpr std::size_t kMinutes = kClose - kOpen;

    std::vector<Candle> c;
    Date d{2024, 1, 1};  // Monday
    for (int day = 0; day < kDaysCount; ++day) {
        const auto path = mc::generate_gbm_path(100.0, 0.0, kSigma, kT, kMinutes,
                                                1000 + static_cast<std::uint64_t>(day));
        for (std::size_t k = 0; k < kMinutes; ++k) {
            c.push_back(make_candle(d, kOpen + static_cast<int>(k), path[k], path[k + 1]));
        }
        c.push_back(make_candle(d, kEvening, path.back(), path.back()));
        d = next_weekday(d);
    }

    const auto res = vol::compute_daily_rv(c);
    EXPECT_TRUE(res.excluded.empty());
    ASSERT_EQ(res.days.size(), static_cast<std::size_t>(kDaysCount));
    double sum = 0.0;
    for (const auto& x : res.days) {
        sum += x.rv;
    }
    const double mean = sum / kDaysCount;
    const double expected = kSigma * kSigma * kT;
    const double tol = 4.0 * std::sqrt(2.0 / (104.0 * kDaysCount));
    EXPECT_NEAR(mean / expected, 1.0, tol);
}
