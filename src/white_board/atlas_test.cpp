#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <limits>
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

TEST(AtlasTest, InvalidHandlesAndZeroAreaImagesReturnEmpty) {
  Atlas atlas(64, 64);
  std::vector<uint8_t> pixels(8 * 8 * 4, 0xFF);

  EXPECT_EQ(atlas.AddImage(pixels.data(), 8, 8, Rect(0, 0, 0, 8)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 8, 8, Rect(0, 0, 8, 0)), 0);

  Rect uv;
  EXPECT_TRUE(atlas.RequestImageUse(0, &uv));
  EXPECT_EQ(uv, Rect(0, 0, 0, 0));
  EXPECT_FALSE(atlas.RequestImageUse(99999, &uv));
  EXPECT_EQ(atlas.GetSize(99999), Size(0, 0));
}

TEST(AtlasTest, OptimizeAndResetRepackAndMaintainValidWhitePixelUV) {
  Atlas atlas(64, 64);
  std::vector<uint8_t> pixels(16 * 16 * 4, 0xCC);

  const AtlasHandle h1 =
      atlas.AddImage(pixels.data(), 16, 16, Rect(0, 0, 16, 16));
  const AtlasHandle h2 =
      atlas.AddImage(pixels.data(), 16, 16, Rect(0, 0, 16, 16));
  ASSERT_NE(h1, 0);
  ASSERT_NE(h2, 0);

  Rect uv1;
  Rect uv2;
  ASSERT_TRUE(atlas.RequestImageUse(h1, &uv1));
  ASSERT_TRUE(atlas.RequestImageUse(h2, &uv2));
  EXPECT_FALSE(uv1.Intersects(uv2));

  EXPECT_TRUE(atlas.Optimize());
  const math::Vector2 wp_after_opt = atlas.GetWhitePixelUV();
  EXPECT_GE(wp_after_opt.x, 0.0f);
  EXPECT_LT(wp_after_opt.x, 64.0f);
  EXPECT_GE(wp_after_opt.y, 0.0f);
  EXPECT_LT(wp_after_opt.y, 64.0f);

  // After Reset(), previously packed images can still be re-requested on demand.
  atlas.Reset();
  ASSERT_TRUE(atlas.RequestImageUse(h1, &uv1));
  EXPECT_EQ(uv1.Size(), Size(16, 16));
}

TEST(AtlasTest, DeleteImageRefusesToDeleteInternalWhitePixel) {
  Atlas atlas(64, 64);
  std::vector<uint8_t> pixels(8 * 8 * 4, 0xFF);

  // Atlas constructs its internal 2x2 white pixel immediately before the first
  // user image handle is issued.
  const AtlasHandle user_handle =
      atlas.AddImage(pixels.data(), 8, 8, Rect(0, 0, 8, 8));
  ASSERT_GT(user_handle, 1);
  const AtlasHandle white_pixel_handle = user_handle - 1;
  ASSERT_EQ(atlas.GetSize(white_pixel_handle), Size(2, 2));

  // Attempting to delete the internal white pixel must be ignored so
  // white_pixel_ cannot dangle across Optimize() / Reset().
  atlas.DeleteImage(white_pixel_handle);

  EXPECT_EQ(atlas.GetSize(white_pixel_handle), Size(2, 2));
  Rect uv;
  EXPECT_TRUE(atlas.RequestImageUse(white_pixel_handle, &uv));
  EXPECT_EQ(uv.Size(), Size(2, 2));

  EXPECT_TRUE(atlas.Optimize());
  atlas.Reset();
  const math::Vector2 wp = atlas.GetWhitePixelUV();
  EXPECT_GE(wp.x, 0.0f);
  EXPECT_LT(wp.x, 64.0f);
  EXPECT_GE(wp.y, 0.0f);
  EXPECT_LT(wp.y, 64.0f);
}

TEST(AtlasTest, AddImageRejectsNullNegativeInvertedAndOutOfBoundsRects) {
  Atlas atlas(64, 64);
  std::vector<uint8_t> pixels(8 * 8 * 4, 0xFF);

  // Null pixel pointer and non-positive source dimensions.
  EXPECT_EQ(atlas.AddImage(nullptr, 8, 8, Rect(0, 0, 8, 8)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 0, 8, Rect(0, 0, 4, 4)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), -8, 8, Rect(0, 0, 4, 4)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 8, -8, Rect(0, 0, 4, 4)), 0);

  // Inverted rect (Area() == 64 > 0, but negative width and height).
  EXPECT_EQ(atlas.AddImage(pixels.data(), 8, 8, Rect(8, 8, 0, 0)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 8, 8, Rect(6, 0, 2, 4)), 0);

  // Out-of-bounds rects (negative origin or extending past source bounds).
  EXPECT_EQ(atlas.AddImage(pixels.data(), 8, 8, Rect(-1, 0, 4, 4)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 8, 8, Rect(0, -1, 4, 4)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 8, 8, Rect(4, 0, 10, 4)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 8, 8, Rect(0, 4, 4, 10)), 0);
}

TEST(AtlasTest, InvalidDimensionsDoNotDereferenceNullOnPackOptimizeOrReset) {
  std::vector<uint8_t> pixels(4 * 4 * 4, 0xFF);
  for (const auto [w, h] :
       {std::pair{0, 0}, std::pair{-16, 16}, std::pair{16, 0}}) {
    Atlas atlas(w, h);
    EXPECT_EQ(atlas.GetXRes(), 0);
    EXPECT_EQ(atlas.GetYRes(), 0);

    const AtlasHandle handle =
        atlas.AddImage(pixels.data(), 4, 4, Rect(0, 0, 4, 4));
    Rect uv;
    EXPECT_FALSE(atlas.RequestImageUse(handle, &uv));
    EXPECT_FALSE(atlas.Optimize());
    EXPECT_FALSE(atlas.Reset());
  }
}

TEST(AtlasTest, OptimizeFailureStillPacksWhitePixelAndUpdatesPosition) {
  // 16x16 atlas: can hold the 2x2 white pixel plus one 14x14 image, but not
  // two 14x14 images.
  Atlas atlas(16, 16);
  std::vector<uint8_t> pixels(14 * 14 * 4, 0xAA);

  const AtlasHandle h1 = atlas.AddImage(pixels.data(), 14, 14, Rect(0, 0, 14, 14));
  const AtlasHandle h2 = atlas.AddImage(pixels.data(), 14, 14, Rect(0, 0, 14, 14));
  ASSERT_NE(h1, 0);
  ASSERT_NE(h2, 0);

  // Mark h1 required, Reset() (which keeps required_ flags), then mark h2
  // required so both 14x14 images are required simultaneously.
  Rect uv1, uv2;
  ASSERT_TRUE(atlas.RequestImageUse(h1, &uv1));
  ASSERT_TRUE(atlas.Reset());
  ASSERT_TRUE(atlas.RequestImageUse(h2, &uv2));

  // Optimize must fail because both required 14x14 images cannot fit, yet the
  // internal 2x2 white pixel must still be packed at (0, 0) with UV (1, 1).
  EXPECT_FALSE(atlas.Optimize());
  const math::Vector2 wp = atlas.GetWhitePixelUV();
  EXPECT_FLOAT_EQ(wp.x, 1.0f);
  EXPECT_FLOAT_EQ(wp.y, 1.0f);

  // One of the two 14x14 images was packed before failure and must not overlap
  // the 2x2 white pixel.
  const bool h1_packed = atlas.RequestImageUse(h1, &uv1);
  const bool h2_packed = atlas.RequestImageUse(h2, &uv2);
  EXPECT_TRUE(h1_packed || h2_packed);
  if (h1_packed) EXPECT_FALSE(uv1.Intersects(Rect(0, 0, 2, 2)));
  if (h2_packed) EXPECT_FALSE(uv2.Intersects(Rect(0, 0, 2, 2)));
}

TEST(AtlasTest, AddImageRejectsExtremeBoundsWithoutSignedOverflow) {
  Atlas atlas(64, 64);
  std::vector<uint8_t> pixels(16 * 16 * 4, 0xFF);
  constexpr int32_t kMin = std::numeric_limits<int32_t>::min();
  constexpr int32_t kMax = std::numeric_limits<int32_t>::max();

  EXPECT_EQ(atlas.AddImage(pixels.data(), 16, 16, Rect(kMin, 0, 10, 10)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 16, 16, Rect(0, kMin, 10, 10)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 16, 16, Rect(0, 0, kMax, 10)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 16, 16, Rect(10, 0, 5, 10)), 0);
  EXPECT_EQ(atlas.AddImage(pixels.data(), 16, 16, Rect(0, 10, 10, 5)), 0);

  AtlasImage bad_img(pixels.data(), 16, 16, Rect(kMin, 0, 10, 10));
  EXPECT_EQ(bad_img.GetSize(), math::Size(0, 0));
  EXPECT_EQ(bad_img.GetImage(), nullptr);
}

TEST(AtlasTest, GetResolutionAndWhitePixelSnapshot) {
  Atlas atlas(128, 256);
  EXPECT_EQ(atlas.GetResolution(), math::Size(128, 256));

  math::Point uv(-1, -1);
  math::Size res(0, 0);
  ASSERT_TRUE(atlas.GetWhitePixelAndResolution(&uv, &res));
  EXPECT_EQ(uv, atlas.GetWhitePixelUV());
  EXPECT_EQ(res, math::Size(128, 256));

  // Zero-dimension atlas must report false from GetWhitePixelAndResolution.
  Atlas empty_atlas(0, 0);
  EXPECT_EQ(empty_atlas.GetResolution(), math::Size(0, 0));
  EXPECT_FALSE(empty_atlas.GetWhitePixelAndResolution(&uv, &res));
}

}  // namespace
}  // namespace gui
