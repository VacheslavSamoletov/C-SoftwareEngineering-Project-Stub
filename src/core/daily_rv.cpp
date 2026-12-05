#include "daily_rv.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace vol {

namespace {

constexpr int kWindowBegin = 10 * 60;       // 10:00
constexpr int kWindowEnd = 18 * 60 + 40;    // 18:40, exclusive for candle begin
constexpr int kWindowMinutes = kWindowEnd - kWindowBegin;  // 520
constexpr int kGridStep = 5;
constexpr int kEveningStart = 19 * 60 + 5;  // 19:05

bool same_key(const Candle& a, const Candle& b) {
    return a.date == b.date && a.minute == b.minute;
}

bool valid_price(double p) { return std::isfinite(p) && p > 0.0; }

// Candles of one date, sorted by minute, no duplicates.
// Returns true and sets rv on success, otherwise sets the reason.
bool process_day(const Candle* first, const Candle* last, int required, double& rv,
                 int& n_window, ExclusionReason& reason) {
    if (weekday(first->date) >= 5) {
        reason = ExclusionReason::weekend;
        return false;
    }
    if ((last - 1)->minute < kEveningStart) {
        reason = ExclusionReason::no_evening_session;
        return false;
    }
    const Candle* w_begin = std::find_if(
        first, last, [](const Candle& c) { return c.minute >= kWindowBegin; });
    const Candle* w_end =
        std::find_if(w_begin, last, [](const Candle& c) { return c.minute >= kWindowEnd; });
    n_window = static_cast<int>(w_end - w_begin);
    if (n_window < required) {
        reason = ExclusionReason::too_few_candles;
        return false;
    }
    if (n_window == 0 || w_begin->minute >= kWindowBegin + kGridStep) {
        reason = ExclusionReason::no_open_price;
        return false;
    }

    double prev = w_begin->open;
    if (!valid_price(prev)) {
        reason = ExclusionReason::invalid_price;
        return false;
    }
    double sum = 0.0;
    const Candle* c = w_begin;
    for (int tau = kWindowBegin + kGridStep; tau <= kWindowEnd; tau += kGridStep) {
        // Advance to the last window candle with begin < tau.
        while (c + 1 != w_end && (c + 1)->minute < tau) {
            ++c;
        }
        const double p = c->close;
        if (!valid_price(p)) {
            reason = ExclusionReason::invalid_price;
            return false;
        }
        const double r = std::log(p / prev);
        sum += r * r;
        prev = p;
    }
    rv = sum;
    return true;
}

}  // namespace

const char* to_string(ExclusionReason reason) {
    switch (reason) {
        case ExclusionReason::weekend:
            return "weekend";
        case ExclusionReason::no_evening_session:
            return "no_evening_session";
        case ExclusionReason::too_few_candles:
            return "too_few_candles";
        case ExclusionReason::no_open_price:
            return "no_open_price";
        case ExclusionReason::invalid_price:
            return "invalid_price";
    }
    return "unknown";
}

long long days_from_civil(const Date& d) {
    const long long m = d.month;
    const long long y = static_cast<long long>(d.year) - (m <= 2 ? 1 : 0);
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const long long yoe = y - era * 400;                                     // [0, 399]
    const long long doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d.day - 1;  // [0, 365]
    const long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;              // [0, 146096]
    return era * 146097 + doe - 719468;
}

int weekday(const Date& d) {
    // 1970-01-01 was a Thursday (index 3 with Monday = 0).
    const long long z = days_from_civil(d);
    return static_cast<int>(((z + 3) % 7 + 7) % 7);
}

DailyRvResult compute_daily_rv(std::vector<Candle> candles, const DailyRvParams& params) {
    if (!(params.min_fill > 0.0 && params.min_fill <= 1.0)) {
        throw std::invalid_argument("min_fill must be in (0, 1]");
    }
    // The epsilon keeps e.g. 0.8 * 520 = 416.00000000000006 from rounding up to 417.
    const int required =
        static_cast<int>(std::ceil(params.min_fill * kWindowMinutes - 1e-9));

    std::stable_sort(candles.begin(), candles.end(), [](const Candle& a, const Candle& b) {
        if (a.date != b.date) {
            return a.date < b.date;
        }
        return a.minute < b.minute;
    });
    const auto unique_end = std::unique(candles.begin(), candles.end(), same_key);

    DailyRvResult result;
    result.duplicates = static_cast<std::size_t>(candles.end() - unique_end);
    candles.erase(unique_end, candles.end());

    const Candle* p = candles.data();
    const Candle* end = p + candles.size();
    while (p != end) {
        const Candle* day_end = p;
        while (day_end != end && day_end->date == p->date) {
            ++day_end;
        }
        double rv = 0.0;
        int n_window = 0;
        ExclusionReason reason = ExclusionReason::weekend;
        if (process_day(p, day_end, required, rv, n_window, reason)) {
            result.days.push_back({p->date, rv, n_window});
        } else {
            result.excluded.push_back({p->date, reason});
        }
        p = day_end;
    }
    return result;
}

double annualized_vol_pct(double rv) { return 100.0 * std::sqrt(252.0 * rv); }

}  // namespace vol
