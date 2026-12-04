#include "csv_snapshot.hpp"

#include <gtest/gtest.h>

#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::string data_file(const std::string& name) {
    return std::string(VOL_TEST_DATA_DIR) + "/" + name;
}

// Asserts that reading `name` throws and the message contains every fragment.
void expect_error(const std::string& name, std::initializer_list<std::string> fragments) {
    try {
        vol::read_candle_snapshot(data_file(name));
        ADD_FAILURE() << "no exception for " << name;
    } catch (const std::runtime_error& e) {
        const std::string what = e.what();
        for (const auto& f : fragments) {
            EXPECT_NE(what.find(f), std::string::npos)
                << "'" << f << "' not found in: " << what;
        }
    }
}

void expect_same(const std::vector<vol::Candle>& a, const std::vector<vol::Candle>& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].date, b[i].date) << "i = " << i;
        EXPECT_EQ(a[i].minute, b[i].minute) << "i = " << i;
        EXPECT_EQ(a[i].open, b[i].open) << "i = " << i;
        EXPECT_EQ(a[i].high, b[i].high) << "i = " << i;
        EXPECT_EQ(a[i].low, b[i].low) << "i = " << i;
        EXPECT_EQ(a[i].close, b[i].close) << "i = " << i;
        EXPECT_EQ(a[i].volume, b[i].volume) << "i = " << i;
        EXPECT_EQ(a[i].value, b[i].value) << "i = " << i;
    }
}

}  // namespace

TEST(CsvSnapshot, ReadsNormalFile) {
    const auto c = vol::read_candle_snapshot(data_file("normal.csv"));
    ASSERT_EQ(c.size(), 5u);

    // 2026-11-24 10:00:00,288.36,288.36,288.24,288.24,5350,1542405.440000003
    EXPECT_EQ(c.front().date, (vol::Date{2026, 11, 24}));
    EXPECT_EQ(c.front().minute, 10 * 60);
    EXPECT_DOUBLE_EQ(c.front().open, 288.36);
    EXPECT_DOUBLE_EQ(c.front().high, 288.36);
    EXPECT_DOUBLE_EQ(c.front().low, 288.24);
    EXPECT_DOUBLE_EQ(c.front().close, 288.24);
    EXPECT_EQ(c.front().volume, 5350);
    EXPECT_DOUBLE_EQ(c.front().value, 1542405.440000003);

    // 2026-11-24 10:04:00,288.51,289,288.51,288.77,77544,22393632.359999996
    EXPECT_EQ(c.back().date, (vol::Date{2026, 11, 24}));
    EXPECT_EQ(c.back().minute, 10 * 60 + 4);
    EXPECT_DOUBLE_EQ(c.back().open, 288.51);
    EXPECT_DOUBLE_EQ(c.back().high, 289.0);
    EXPECT_DOUBLE_EQ(c.back().low, 288.51);
    EXPECT_DOUBLE_EQ(c.back().close, 288.77);
    EXPECT_EQ(c.back().volume, 77544);
    EXPECT_DOUBLE_EQ(c.back().value, 22393632.359999996);
}

TEST(CsvSnapshot, ColumnOrderAndExtraColumnsDoNotMatter) {
    expect_same(vol::read_candle_snapshot(data_file("reordered.csv")),
                vol::read_candle_snapshot(data_file("normal.csv")));
}

TEST(CsvSnapshot, CrlfLineEndings) {
    expect_same(vol::read_candle_snapshot(data_file("crlf.csv")),
                vol::read_candle_snapshot(data_file("normal.csv")));
}

TEST(CsvSnapshot, HeaderOnlyGivesEmptyVector) {
    EXPECT_TRUE(vol::read_candle_snapshot(data_file("header_only.csv")).empty());
}

TEST(CsvSnapshot, TrailingEmptyLinesAreIgnored) {
    EXPECT_EQ(vol::read_candle_snapshot(data_file("trailing_empty_lines.csv")).size(), 2u);
}

TEST(CsvSnapshot, EmptyFileIsError) { expect_error("empty.csv", {"empty.csv", "empty"}); }

TEST(CsvSnapshot, MissingFileIsError) {
    expect_error("no_such_file.csv", {"no_such_file.csv", "cannot open"});
}

TEST(CsvSnapshot, MissingColumnIsNamed) {
    expect_error("missing_close.csv", {"missing_close.csv:1:", "'close'"});
}

TEST(CsvSnapshot, NonNumericValueReportsLine) {
    expect_error("bad_number_line4.csv", {"bad_number_line4.csv:4:", "close", "abc"});
}

TEST(CsvSnapshot, GarbageAfterNumberIsError) {
    expect_error("trailing_garbage.csv", {"trailing_garbage.csv:2:", "open"});
}

// Real pitfall from docs/data-recon.md §5.6: terminal escape codes before the date.
TEST(CsvSnapshot, TerminalEscapeBeforeDateIsError) {
    expect_error("terminal_escape.csv", {"terminal_escape.csv:2:", "begin"});
}

TEST(CsvSnapshot, NonZeroSecondsIsError) {
    expect_error("bad_seconds.csv", {"bad_seconds.csv:2:", "begin"});
}

TEST(CsvSnapshot, InvalidMonthIsError) {
    expect_error("bad_month.csv", {"bad_month.csv:2:", "begin"});
}

TEST(CsvSnapshot, EmptyLineInTheMiddleIsError) {
    expect_error("empty_line_middle.csv", {"empty_line_middle.csv:3:", "empty line"});
}
