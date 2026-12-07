#include <gtest/gtest.h>

#include <cstdlib>

#include "WakeSchedule.h"

using namespace wakeschedule;

namespace {

// Local-time epoch for a date in the TZ set by the fixture.
time_t at(int y, int mo, int d, int h, int mi) {
  struct tm t = {};
  t.tm_year = y - 1900;
  t.tm_mon = mo - 1;
  t.tm_mday = d;
  t.tm_hour = h;
  t.tm_min = mi;
  t.tm_isdst = -1;
  return mktime(&t);
}

class WakeScheduleTest : public ::testing::Test {
 protected:
  void SetUp() override {
    setenv("TZ", "PST8PDT,M3.2.0,M11.1.0", 1);
    tzset();
  }
};

}  // namespace

TEST_F(WakeScheduleTest, ParsesIntervals) {
  EXPECT_EQ(parseInterval("4h"), 4u * 3600);
  EXPECT_EQ(parseInterval("90m"), 90u * 60);
  EXPECT_EQ(parseInterval("1h30m"), 90u * 60);
  EXPECT_EQ(parseInterval(" 2H 15M "), 135u * 60);
  EXPECT_EQ(parseInterval("240"), 240u * 60);
}

TEST_F(WakeScheduleTest, IntervalOffAndGarbage) {
  EXPECT_EQ(parseInterval(""), 0u);
  EXPECT_EQ(parseInterval("off"), 0u);
  EXPECT_EQ(parseInterval("0"), 0u);
  EXPECT_EQ(parseInterval("4x"), 0u);
  EXPECT_EQ(parseInterval("h"), 0u);
  EXPECT_EQ(parseInterval("10 20"), 0u);
  EXPECT_EQ(parseInterval(nullptr), 0u);
}

TEST_F(WakeScheduleTest, ParsesTimes) {
  int m[MAX_TIMES];
  ASSERT_EQ(parseTimes("06:00", m, MAX_TIMES), 1);
  EXPECT_EQ(m[0], 360);
  ASSERT_EQ(parseTimes("6:00, 18:30", m, MAX_TIMES), 2);
  EXPECT_EQ(m[1], 18 * 60 + 30);
  EXPECT_EQ(parseTimes("24:00", m, MAX_TIMES), 0);
  EXPECT_EQ(parseTimes("6:0", m, MAX_TIMES), 0);
  EXPECT_EQ(parseTimes("6:00;7:00", m, MAX_TIMES), 0);
  EXPECT_EQ(parseTimes("", m, MAX_TIMES), 0);
}

TEST_F(WakeScheduleTest, NextTimeOfDay) {
  const time_t now = at(2026, 12, 7, 5, 0);
  EXPECT_EQ(nextWake("", "06:00", now), 3600u);
  EXPECT_EQ(nextWake("", "06:00,04:00", now), 3600u);
  // Past the last slot today: tomorrow's first.
  EXPECT_EQ(nextWake("", "04:00", now), 23u * 3600);
  // A wake that lands just before its slot does not re-arm for the same slot.
  EXPECT_EQ(nextWake("", "06:00", at(2026, 12, 7, 5, 59) + 30), 24u * 3600 + 30);
}

TEST_F(WakeScheduleTest, TimeOfDayAcrossDst) {
  // 2026-03-08 is the US spring-forward day: 01:00 -> 06:00 local is 4 hours.
  EXPECT_EQ(nextWake("", "06:00", at(2026, 3, 8, 1, 0)), 4u * 3600);
}

TEST_F(WakeScheduleTest, AtWinsOverEveryOnlyWithAClock) {
  const time_t now = at(2026, 12, 7, 5, 0);
  EXPECT_EQ(nextWake("4h", "06:00", now), 3600u);
  EXPECT_EQ(nextWake("4h", "06:00", 1000), 4u * 3600);  // clock never set
  EXPECT_EQ(nextWake("4h", "", now), 4u * 3600);
  EXPECT_EQ(nextWake("", "", now), 0u);
  EXPECT_EQ(nextWake("off", "off", now), 0u);
}

TEST_F(WakeScheduleTest, Clamps) {
  EXPECT_EQ(nextWake("1m", "", 0), MIN_WAKE_SECONDS);
  EXPECT_EQ(nextWake("9999999", "", 0), 0u);  // over the parse cap: invalid
  EXPECT_EQ(nextWake("200h", "", 0), MAX_WAKE_SECONDS);
}
