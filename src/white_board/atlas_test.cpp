#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <thread>
#include <unordered_set>
#include <vector>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Rect;
using math::Size;

TEST(AtlasTest, DeleteImageDetachesNodeAndInvalidatesCache) {
  Atlas atlas(64, 64);
  std::vector<uint8_t> pixels(8 * 8 * 4, 0xAB);

  const AtlasHandle handle =
      atlas.AddImage(pixels.data(), 8, 8, Rect(0, 0, 8, 8));
  ASSERT_NE(handle, 0);

  Rect uv;
  ASSERT_TRUE(atlas.RequestImageUse(handle, &uv));
  EXPECT_EQ(uv.Size(), Size(8, 8));
  EXPECT_EQ(atlas.GetSize(handle), Size(8, 8));

  atlas.DeleteImage(handle);

  EXPECT_EQ(atlas.GetSize(handle), Size(0, 0));
  EXPECT_FALSE(atlas.RequestImageUse(handle, &uv));
}

TEST(AtlasTest, ConcurrentAddRequestDeleteOptimizeAndResetAreThreadSafe) {
  Atlas atlas(256, 256);
  std::vector<uint8_t> pixels(8 * 8 * 4, 0xFF);

  constexpr int kIterations = 400;
  std::atomic<AtlasHandle> shared_handle{0};
  std::atomic<bool> stop{false};

  std::vector<AtlasHandle> thread1_handles;
  std::vector<AtlasHandle> thread2_handles;
  thread1_handles.reserve(kIterations);
  thread2_handles.reserve(kIterations);

  std::thread producer1([&] {
    for (int i = 0; i < kIterations; ++i) {
      const AtlasHandle h =
          atlas.AddImage(pixels.data(), 8, 8, Rect(0, 0, 8, 8));
      thread1_handles.push_back(h);
      shared_handle.store(h, std::memory_order_release);
      Rect uv;
      atlas.RequestImageUse(h, &uv);
      (void)atlas.GetSize(h);
      atlas.DeleteImage(h);
    }
  });

  std::thread producer2([&] {
    for (int i = 0; i < kIterations; ++i) {
      const AtlasHandle h =
          atlas.AddImage(pixels.data(), 8, 8, Rect(0, 0, 8, 8));
      thread2_handles.push_back(h);
      Rect uv;
      atlas.RequestImageUse(h, &uv);
      atlas.DeleteImage(h);
    }
  });

  std::thread reader([&] {
    while (!stop.load(std::memory_order_acquire)) {
      const AtlasHandle h = shared_handle.load(std::memory_order_acquire);
      if (h != 0) {
        Rect uv;
        atlas.RequestImageUse(h, &uv);
        (void)atlas.GetSize(h);
      }
      (void)atlas.GetWhitePixelUV();
    }
  });

  std::thread optimizer([&] {
    for (int i = 0; i < 40; ++i) {
      atlas.ClearImageUsageflags();
      if (i % 5 == 0) {
        atlas.Reset();
      } else {
        atlas.Optimize();
      }
    }
  });

  producer1.join();
  producer2.join();
  optimizer.join();
  stop.store(true, std::memory_order_release);
  reader.join();

  // Verify every generated handle was non-zero and unique across threads.
  std::unordered_set<AtlasHandle> unique_handles;
  for (AtlasHandle h : thread1_handles) {
    EXPECT_NE(h, 0);
    EXPECT_TRUE(unique_handles.insert(h).second);
  }
  for (AtlasHandle h : thread2_handles) {
    EXPECT_NE(h, 0);
    EXPECT_TRUE(unique_handles.insert(h).second);
  }

  // Atlas remains consistent after concurrent stress.
  EXPECT_TRUE(atlas.Optimize());
  const AtlasHandle final_handle =
      atlas.AddImage(pixels.data(), 8, 8, Rect(0, 0, 8, 8));
  ASSERT_NE(final_handle, 0);
  Rect uv;
  EXPECT_TRUE(atlas.RequestImageUse(final_handle, &uv));
  EXPECT_EQ(uv.Size(), Size(8, 8));
}

}  // namespace
}  // namespace gui
