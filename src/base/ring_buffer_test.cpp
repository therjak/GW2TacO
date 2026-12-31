// SPDX-License-Identifier: Apache-2.0
#include "src/base/ring_buffer.h"

#include <gtest/gtest.h>

namespace {

TEST(RingBufferTest, EmptyOnConstruction) {
  RingBuffer<int, 4> buf;
  EXPECT_EQ(buf.NumItems(), 0);
}

TEST(RingBufferTest, AddWithinCapacity) {
  RingBuffer<int, 4> buf;
  buf.Add(10);
  buf += 20;
  buf.Add(30);

  ASSERT_EQ(buf.NumItems(), 3);
  EXPECT_EQ(buf[0], 10);
  EXPECT_EQ(buf[1], 20);
  EXPECT_EQ(buf[2], 30);
}

TEST(RingBufferTest, WrapsAroundAndKeepsMostRecent) {
  RingBuffer<int, 3> buf;
  for (int i = 1; i <= 10; ++i) {
    buf.Add(i);
  }

  ASSERT_EQ(buf.NumItems(), 3);
  EXPECT_EQ(buf[0], 8);
  EXPECT_EQ(buf[1], 9);
  EXPECT_EQ(buf[2], 10);

  const auto& const_buf = buf;
  EXPECT_EQ(const_buf[0], 8);
  EXPECT_EQ(const_buf[2], 10);
}

TEST(RingBufferTest, MutableIndexAndFlush) {
  RingBuffer<int, 3> buf;
  buf.Add(1);
  buf.Add(2);
  buf[1] = 42;
  EXPECT_EQ(buf[1], 42);

  buf.Flush();
  EXPECT_EQ(buf.NumItems(), 0);

  buf.Add(100);
  ASSERT_EQ(buf.NumItems(), 1);
  EXPECT_EQ(buf[0], 100);
}

}  // namespace
