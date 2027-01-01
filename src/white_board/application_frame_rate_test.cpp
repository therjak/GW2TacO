#include <gtest/gtest.h>

#include <cstdint>

import whiteboard;

namespace gui {
namespace {

class TestFrameRateApplication : public Application {
 public:
  void AddFrameTime(int32_t frame_time_ms) { RecordFrameTime(frame_time_ms); }
};

TEST(ApplicationFrameRateTest, EmptyFrameBufferReturnsZero) {
  TestFrameRateApplication app;
  EXPECT_FLOAT_EQ(app.GetFrameRate(), 0.0f);
}

TEST(ApplicationFrameRateTest, PartialFrameBufferAveragesRecordedFrames) {
  TestFrameRateApplication app;
  app.AddFrameTime(10);
  EXPECT_NEAR(app.GetFrameRate(), 100.0f, 1e-3f);

  app.AddFrameTime(30);
  // Average = 20ms -> 50 FPS
  EXPECT_NEAR(app.GetFrameRate(), 50.0f, 1e-3f);
}

TEST(ApplicationFrameRateTest, FullWrappedBufferUsesMostRecentSixtyFrames) {
  TestFrameRateApplication app;
  for (int32_t i = 0; i < 60; ++i) {
    app.AddFrameTime(50);
  }
  EXPECT_NEAR(app.GetFrameRate(), 20.0f, 1e-3f);

  for (int32_t i = 0; i < 60; ++i) {
    app.AddFrameTime(10);
  }
  EXPECT_NEAR(app.GetFrameRate(), 100.0f, 1e-3f);
}

TEST(ApplicationFrameRateTest, ZeroTotalFrameTimeCapsAt9999) {
  TestFrameRateApplication app;
  app.AddFrameTime(0);
  EXPECT_FLOAT_EQ(app.GetFrameRate(), 9999.0f);
}

}  // namespace
}  // namespace gui
