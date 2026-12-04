#include "csv_snapshot.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace vol {
namespace {

constexpr std::array<std::string_view, 7> kRequiredColumns = {
    "begin", "open", "high", "low", "close", "volume", "value"};

// Column positions of the required fields, in kRequiredColumns order.
using ColumnIndex = std::array<std::size_t, kRequiredColumns.size()>;

[[noreturn]] void fail(const std::filesystem::path& path, std::size_t line,
                       const std::string& reason) {
    throw std::runtime_error(path.string() + ":" + std::to_string(line) + ": " + reason);
}

// Replaces control characters so that error messages stay readable in a terminal.
std::string printable(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7f) {
            c = '?';
        }
    }
    return out;
}

std::vector<std::string_view> split(std::string_view line) {
    std::vector<std::string_view> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t comma = line.find(',', start);
        if (comma == std::string_view::npos) {
            fields.push_back(line.substr(start));
            return fields;
        }
        fields.push_back(line.substr(start, comma - start));
        start = comma + 1;
    }
}

bool parse_double(std::string_view s, double& out) {
    const char* end = s.data() + s.size();
    const auto [ptr, ec] = std::from_chars(s.data(), end, out);
    return ec == std::errc() && ptr == end && std::isfinite(out);
}

bool parse_int64(std::string_view s, std::int64_t& out) {
    const char* end = s.data() + s.size();
    const auto [ptr, ec] = std::from_chars(s.data(), end, out);
    return ec == std::errc() && ptr == end;
}

// Parses exactly `width` decimal digits starting at `pos`.
bool parse_digits(std::string_view s, std::size_t pos, std::size_t width, int& out) {
    out = 0;
    for (std::size_t i = pos; i < pos + width; ++i) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
        out = out * 10 + (s[i] - '0');
    }
    return true;
}

int days_in_month(int year, int month) {
    static constexpr std::array<int, 12> kDays = {31, 28, 31, 30, 31, 30,
                                                  31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return (month == 2 && leap) ? 29 : kDays[static_cast<std::size_t>(month - 1)];
}

// Parses "YYYY-MM-DD hh:mm:ss" (seconds must be 00) into date and minute of day.
bool parse_begin(std::string_view s, Date& date, int& minute) {
    // Positions:   0123456789012345678
    //              YYYY-MM-DD hh:mm:ss
    if (s.size() != 19 || s[4] != '-' || s[7] != '-' || s[10] != ' ' || s[13] != ':' ||
        s[16] != ':') {
        return false;
    }
    int hh = 0;
    int mm = 0;
    int ss = 0;
    if (!parse_digits(s, 0, 4, date.year) || !parse_digits(s, 5, 2, date.month) ||
        !parse_digits(s, 8, 2, date.day) || !parse_digits(s, 11, 2, hh) ||
        !parse_digits(s, 14, 2, mm) || !parse_digits(s, 17, 2, ss)) {
        return false;
    }
    if (date.month < 1 || date.month > 12 || date.day < 1 ||
        date.day > days_in_month(date.year, date.month) || hh > 23 || mm > 59 || ss != 0) {
        return false;
    }
    minute = hh * 60 + mm;
    return true;
}

ColumnIndex parse_header(const std::filesystem::path& path, std::string_view header,
                         std::size_t& n_columns) {
    constexpr std::string_view kBom = "\xEF\xBB\xBF";
    if (header.substr(0, kBom.size()) == kBom) {
        header.remove_prefix(kBom.size());
    }
    const auto names = split(header);
    n_columns = names.size();

    std::map<std::string_view, std::size_t> position;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (!position.emplace(names[i], i).second) {
            fail(path, 1, "duplicate column '" + printable(names[i]) + "'");
        }
    }

    ColumnIndex index{};
    for (std::size_t k = 0; k < kRequiredColumns.size(); ++k) {
        const auto it = position.find(kRequiredColumns[k]);
        if (it == position.end()) {
            fail(path, 1, "missing column '" + std::string(kRequiredColumns[k]) + "'");
        }
        index[k] = it->second;
    }
    return index;
}

Candle parse_row(const std::filesystem::path& path, std::size_t line_no,
                 std::string_view line, const ColumnIndex& index, std::size_t n_columns) {
    const auto fields = split(line);
    if (fields.size() != n_columns) {
        fail(path, line_no,
             "expected " + std::to_string(n_columns) + " fields, got " +
                 std::to_string(fields.size()));
    }

    Candle c;
    const std::string_view begin = fields[index[0]];
    if (!parse_begin(begin, c.date, c.minute)) {
        fail(path, line_no,
             "bad begin '" + printable(begin) + "', expected 'YYYY-MM-DD hh:mm:00'");
    }

    // Price and value columns, in kRequiredColumns order (volume handled apart).
    const std::array<std::pair<std::size_t, double*>, 5> doubles = {{
        {1, &c.open}, {2, &c.high}, {3, &c.low}, {4, &c.close}, {6, &c.value}}};
    for (const auto& [k, target] : doubles) {
        const std::string_view field = fields[index[k]];
        if (!parse_double(field, *target)) {
            fail(path, line_no,
                 "bad " + std::string(kRequiredColumns[k]) + " '" + printable(field) + "'");
        }
    }

    const std::string_view volume = fields[index[5]];
    if (!parse_int64(volume, c.volume)) {
        fail(path, line_no, "bad volume '" + printable(volume) + "'");
    }
    return c;
}

}  // namespace

std::vector<Candle> read_candle_snapshot(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error(path.string() + ": cannot open file");
    }

    std::string line;
    std::size_t line_no = 0;
    auto next_line = [&]() -> bool {
        if (!std::getline(in, line)) {
            return false;
        }
        ++line_no;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        return true;
    };

    if (!next_line()) {
        throw std::runtime_error(path.string() + ": file is empty, expected a header");
    }
    std::size_t n_columns = 0;
    const ColumnIndex index = parse_header(path, line, n_columns);

    std::vector<Candle> candles;
    std::size_t first_empty = 0;  // line number of a pending empty line, 0 if none
    while (next_line()) {
        if (line.empty()) {
            if (first_empty == 0) {
                first_empty = line_no;
            }
            continue;
        }
        if (first_empty != 0) {
            fail(path, first_empty, "empty line in the middle of the file");
        }
        candles.push_back(parse_row(path, line_no, line, index, n_columns));
    }
    return candles;
}

}  // namespace vol
