#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include "src/base/color.h"

import math;
import whiteboard;

namespace gui {
namespace {

using math::Point;
using math::Rect;

class TestDrawAPI : public DrawAPI {
 public:
  const std::vector<Vertex>& DisplayList() const { return GetDisplayList(); }
  void BindAtlas(Atlas* atlas) { SetAtlas(atlas); }
};

float TotalTriangleArea(const std::vector<Vertex>& vertices) {
  float total = 0.0f;
  for (size_t i = 0; i + 2 < vertices.size(); i += 3) {
    const auto& a = vertices[i].pos;
    const auto& b = vertices[i + 1].pos;
    const auto& c = vertices[i + 2].pos;
    const float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    total += 0.5f * std::fabs(cross);
  }
  return total;
}

TEST(DrawAPITest, TriangleClippedToHeptagonProducesFiveTrianglesInCropRect) {
  TestDrawAPI api;
  const Rect crop(0, 0, 100, 100);
  api.SetParentCropRect(crop);
  api.SetCropRect(crop);

  // Each of the 4 clip planes cuts this triangle, producing a 7-vertex
  // heptagon: (0,40), (40,0), (55,0), (100,90), (100,100), (90,100), (0,55).
  api.DrawTriangle(Point(-10, 50), Point(50, -10), Point(110, 110), 0.0f, 0.0f,
                   1.0f, 0.0f, 1.0f, 1.0f, Color(0xffffffff), Color(0xffffffff),
                   Color(0xffffffff));

  const auto& vertices = api.DisplayList();
  // A 7-vertex fan emits 5 triangles (15 vertices).
  ASSERT_EQ(vertices.size(), 15u);

  for (const Vertex& v : vertices) {
    EXPECT_GE(v.pos.x, -1e-4f);
    EXPECT_LE(v.pos.x, 100.0f + 1e-4f);
    EXPECT_GE(v.pos.y, -1e-4f);
    EXPECT_LE(v.pos.y, 100.0f + 1e-4f);
  }

  // Exact area: 5400 - 75 - 75 - 75 - 25 = 5150.
  EXPECT_NEAR(TotalTriangleArea(vertices), 5150.0f, 1e-2f);
}

TEST(DrawAPITest, DiagonalTriangleOutsideCropRectWithOverlappingAABBEmitsNone) {
  TestDrawAPI api;
  const Rect crop(0, 0, 100, 100);
  api.SetParentCropRect(crop);
  api.SetCropRect(crop);

  // AABB [-50, 10] x [-50, 10] overlaps crop [0, 10] x [0, 10], so this enters
  // Sutherland-Hodgman clipping. After ClipTriX(0, true) all remaining vertices
  // have y < 0, so ClipTriY(0, true) drops VertexCount to 0 before the next two
  // clip passes run.
  api.DrawTriangle(Point(-50, 10), Point(10, -50), Point(-50, -50), 0.0f, 0.0f,
                   1.0f, 0.0f, 0.0f, 1.0f, Color(0xffffffff), Color(0xffffffff),
                   Color(0xffffffff));

  EXPECT_TRUE(api.DisplayList().empty());
}

TEST(DrawAPITest, TriangleWithVerticesOnCropBoundaryIsPreserved) {
  TestDrawAPI api;
  const Rect crop(0, 0, 100, 100);
  api.SetParentCropRect(crop);
  api.SetCropRect(crop);

  api.DrawTriangle(Point(0, 0), Point(100, 0), Point(0, 100), 0.0f, 0.0f, 1.0f,
                   0.0f, 0.0f, 1.0f, Color(0xffffffff), Color(0xffffffff),
                   Color(0xffffffff));

  const auto& vertices = api.DisplayList();
  ASSERT_EQ(vertices.size(), 3u);
  EXPECT_NEAR(TotalTriangleArea(vertices), 5000.0f, 1e-2f);
}

TEST(DrawAPITest, DrawRectClipsToCropRectAppliesOffsetAndOpacity) {
  TestDrawAPI api;
  api.SetParentCropRect(Rect(0, 0, 100, 100));
  api.SetCropRect(Rect(10, 10, 60, 60));
  api.SetOffset(Point(5, 5));
  api.SetOpacity(128);

  // Rect in local coords [0, 80] x [0, 80] -> screen [5, 85] x [5, 85] ->
  // clipped to [10, 60] x [10, 60].
  api.DrawRect(Rect(0, 0, 80, 80), 0.0f, 0.0f, 1.0f, 1.0f, Color(0xffffffff));

  const auto& vertices = api.DisplayList();
  ASSERT_EQ(vertices.size(), 4u);
  EXPECT_FLOAT_EQ(vertices[0].pos.x, 10.0f);
  EXPECT_FLOAT_EQ(vertices[0].pos.y, 10.0f);
  EXPECT_FLOAT_EQ(vertices[2].pos.x, 60.0f);
  EXPECT_FLOAT_EQ(vertices[2].pos.y, 60.0f);
  // Zero opacity must emit nothing.
  TestDrawAPI zero_api;
  zero_api.SetParentCropRect(Rect(0, 0, 100, 100));
  zero_api.SetCropRect(Rect(0, 0, 100, 100));
  zero_api.SetOpacity(0);
  zero_api.DrawRect(Rect(10, 10, 50, 50), 0.0f, 0.0f, 1.0f, 1.0f,
                    Color(0xffffffff));
  EXPECT_TRUE(zero_api.DisplayList().empty());
}

TEST(DrawAPITest, DrawRectOutsideCropRectEmitsNoVertices) {
  TestDrawAPI api;
  api.SetParentCropRect(Rect(0, 0, 100, 100));
  api.SetCropRect(Rect(0, 0, 50, 50));

  api.DrawRect(Rect(60, 60, 90, 90), 0.0f, 0.0f, 1.0f, 1.0f, Color(0xffffffff));
  EXPECT_TRUE(api.DisplayList().empty());
}

TEST(DrawAPITest, DrawRectRotatedEmitsFourVerticesAndRespectsOpacityAndCrop) {
  TestDrawAPI api;
  api.SetParentCropRect(Rect(0, 0, 100, 100));
  api.SetCropRect(Rect(0, 0, 100, 100));

  api.DrawRectRotated(Rect(20, 20, 60, 60), 0.0f, 0.0f, 1.0f, 1.0f,
                      Color(0xffffffff), 0.0f);
  ASSERT_EQ(api.DisplayList().size(), 4u);

  // Completely outside crop rect emits no vertices.
  TestDrawAPI outside_api;
  outside_api.SetParentCropRect(Rect(0, 0, 100, 100));
  outside_api.SetCropRect(Rect(0, 0, 50, 50));
  outside_api.DrawRectRotated(Rect(60, 60, 90, 90), 0.0f, 0.0f, 1.0f, 1.0f,
                              Color(0xffffffff), 0.5f);
  EXPECT_TRUE(outside_api.DisplayList().empty());

  // Zero opacity emits no vertices.
  TestDrawAPI zero_api;
  zero_api.SetParentCropRect(Rect(0, 0, 100, 100));
  zero_api.SetCropRect(Rect(0, 0, 100, 100));
  zero_api.SetOpacity(0);
  zero_api.DrawRectRotated(Rect(20, 20, 60, 60), 0.0f, 0.0f, 1.0f, 1.0f,
                           Color(0xffffffff), 0.5f);
  EXPECT_TRUE(zero_api.DisplayList().empty());
}

TEST(DrawAPITest, ZoomToMouseCenterKeepsCursorWorldPointFixed) {
  Point offset(0, 0);
  float zoom = 1.0f;
  ZoomToMouseCenter(offset, zoom, 2.0f, Point(200, 150));
  EXPECT_FLOAT_EQ(zoom, 2.0f);
  EXPECT_EQ(offset, Point(-200, -150));

  Point int_offset(10, 20);
  int32_t int_zoom = 100;
  ZoomToMouseCenter(int_offset, int_zoom, 200, Point(50, 40));
  EXPECT_EQ(int_zoom, 200);
  EXPECT_EQ(int_offset, Point(-40, -20));
}

TEST(DrawAPITest, DrawAtlasElementTiledHandleZeroDoesNotDivideByZeroOrHang) {
  Atlas atlas(64, 64);
  TestDrawAPI api;
  api.BindAtlas(&atlas);
  api.SetParentCropRect(Rect(0, 0, 200, 200));
  api.SetCropRect(Rect(0, 0, 200, 200));
  api.SetOffset(Point(10, 10));

  api.DrawAtlasElement(0, Rect(0, 0, 100, 100), true, true, false, false);
  EXPECT_TRUE(api.DisplayList().empty());
}

TEST(DrawAPITest,
     DrawAtlasElementTiledWithOffsetCropsInLocalSpaceAndPreservesNarrowCrop) {
  Atlas atlas(64, 64);
  std::vector<uint8_t> pixels(8 * 8 * 4, 0xFF);
  const AtlasHandle h = atlas.AddImage(pixels.data(), 8, 8, Rect(0, 0, 8, 8));
  ASSERT_NE(h, 0);

  TestDrawAPI api;
  api.BindAtlas(&atlas);
  api.SetParentCropRect(Rect(0, 0, 400, 400));
  // Narrower than parent_crop_rect_: 24x16 screen region at (100, 100).
  const Rect narrow_crop(100, 100, 124, 116);
  api.SetCropRect(narrow_crop);
  api.SetOffset(Point(100, 100));

  api.DrawAtlasElement(h, Rect(0, 0, 200, 200), true, true, false, false);

  // Only 3x2 = 6 tiles (24 vertices) fit inside [100, 124] x [100, 116].
  const auto& vertices = api.DisplayList();
  ASSERT_EQ(vertices.size(), 24u);
  for (const Vertex& v : vertices) {
    EXPECT_GE(v.pos.x, 100.0f);
    EXPECT_LE(v.pos.x, 124.0f);
    EXPECT_GE(v.pos.y, 100.0f);
    EXPECT_LE(v.pos.y, 116.0f);
  }
  EXPECT_EQ(api.GetCropRect(), narrow_crop);
}

TEST(DrawAPITest, DrawAtlasElementRotatedAppliesOffsetOnce) {
  Atlas atlas(64, 64);
  std::vector<uint8_t> pixels(8 * 8 * 4, 0xFF);
  const AtlasHandle h = atlas.AddImage(pixels.data(), 8, 8, Rect(0, 0, 8, 8));
  ASSERT_NE(h, 0);

  TestDrawAPI api;
  api.BindAtlas(&atlas);
  api.SetParentCropRect(Rect(0, 0, 400, 400));
  api.SetCropRect(Rect(0, 0, 400, 400));
  api.SetOffset(Point(100, 50));

  api.DrawAtlasElementRotated(h, Rect(10, 20, 30, 40), Color(0xffffffff), 0.0f);

  const auto& vertices = api.DisplayList();
  ASSERT_EQ(vertices.size(), 4u);
  EXPECT_FLOAT_EQ(vertices[0].pos.x, 110.0f);
  EXPECT_FLOAT_EQ(vertices[0].pos.y, 70.0f);
  EXPECT_FLOAT_EQ(vertices[1].pos.x, 130.0f);
  EXPECT_FLOAT_EQ(vertices[1].pos.y, 70.0f);
  EXPECT_FLOAT_EQ(vertices[2].pos.x, 130.0f);
  EXPECT_FLOAT_EQ(vertices[2].pos.y, 90.0f);
  EXPECT_FLOAT_EQ(vertices[3].pos.x, 110.0f);
  EXPECT_FLOAT_EQ(vertices[3].pos.y, 90.0f);
}

TEST(DrawAPITest, MaxBatchVerticesAlignsToPrimitiveStride) {
  const size_t rect_batch = DrawAPI::MaxBatchVertices(DrawMode::WBD_RECTANGLES);
  const size_t line_batch = DrawAPI::MaxBatchVertices(DrawMode::WBD_LINES);
  const size_t tri_batch = DrawAPI::MaxBatchVertices(DrawMode::WBD_TRIANGLES);

  EXPECT_GT(rect_batch, 0u);
  EXPECT_EQ(rect_batch % 4u, 0u);
  EXPECT_GT(line_batch, 0u);
  EXPECT_EQ(line_batch % 2u, 0u);
  EXPECT_GT(tri_batch, 0u);
  EXPECT_EQ(tri_batch % 3u, 0u);
  EXPECT_LE(tri_batch, rect_batch);
  EXPECT_EQ(tri_batch, 16383u);
}

TEST(DrawAPITest, ZeroSizedAndInvertedRectsEmitNoVerticesOrNaNs) {
  TestDrawAPI api;
  api.SetParentCropRect(Rect(0, 0, 100, 100));
  api.SetCropRect(Rect(0, 0, 100, 100));

  // Zero-width and zero-height partially outside crop_rect_ previously divided
  // by 0 and emitted NaN UVs.
  api.DrawRect(Rect(10, -10, 10, 50), 0.0f, 0.0f, 1.0f, 1.0f,
               Color(0xffffffff));
  api.DrawRect(Rect(-10, 10, 50, 10), 0.0f, 0.0f, 1.0f, 1.0f,
               Color(0xffffffff));
  api.DrawRect(Rect(50, 50, 10, 10), 0.0f, 0.0f, 1.0f, 1.0f, Color(0xffffffff));
  api.DrawRectRotated(Rect(10, -10, 10, 50), 0.0f, 0.0f, 1.0f, 1.0f,
                      Color(0xffffffff), 0.5f);
  EXPECT_TRUE(api.DisplayList().empty());
}

TEST(DrawAPITest, DrawRectRotatedClipsAfterRotationInsideCropRect) {
  TestDrawAPI api;
  const Rect crop(0, 0, 100, 100);
  api.SetParentCropRect(crop);
  api.SetCropRect(crop);

  // 40x40 square centered at (90, 50) rotated 45 deg extends past x = 100.
  constexpr float kQuarterPi = 0.78539816339f;
  api.DrawRectRotated(Rect(70, 30, 110, 70), 0.0f, 0.0f, 1.0f, 1.0f,
                      Color(0xffffffff), kQuarterPi);

  const auto& vertices = api.DisplayList();
  ASSERT_GE(vertices.size(), 3u);
  EXPECT_EQ(vertices.size() % 3u, 0u);
  for (const Vertex& v : vertices) {
    EXPECT_FALSE(std::isnan(v.pos.x));
    EXPECT_FALSE(std::isnan(v.pos.y));
    EXPECT_FALSE(std::isnan(v.uv.x));
    EXPECT_FALSE(std::isnan(v.uv.y));
    EXPECT_GE(v.pos.x, -1e-4f);
    EXPECT_LE(v.pos.x, 100.0f + 1e-4f);
    EXPECT_GE(v.pos.y, -1e-4f);
    EXPECT_LE(v.pos.y, 100.0f + 1e-4f);
  }
}

TEST(DrawAPITest, LinesAndTrianglesRespectOpacity) {
  Atlas atlas(64, 64);
  TestDrawAPI api;
  api.BindAtlas(&atlas);
  api.SetParentCropRect(Rect(0, 0, 100, 100));
  api.SetCropRect(Rect(0, 0, 100, 100));

  // Opacity 0 must emit no line or triangle vertices.
  api.SetOpacity(0);
  api.DrawLine(Point(10, 10), Point(90, 90), Color(0xffffffff),
               Color(0xffffffff));
  api.DrawTriangle(Point(10, 10), Point(90, 10), Point(50, 90), 0.0f, 0.0f,
                   1.0f, 0.0f, 0.5f, 1.0f, Color(0xffffffff), Color(0xffffffff),
                   Color(0xffffffff));
  EXPECT_TRUE(api.DisplayList().empty());

  // Half opacity scales vertex alpha for both lines and triangles.
  api.SetOpacity(128);
  api.DrawLine(Point(10, 10), Point(90, 90), Color(0xffffffff),
               Color(0xffffffff));
  ASSERT_EQ(api.DisplayList().size(), 2u);
  EXPECT_EQ(api.DisplayList()[0].color.A(), 128u);
  EXPECT_EQ(api.DisplayList()[1].color.A(), 128u);

  TestDrawAPI tri_api;
  tri_api.SetParentCropRect(Rect(0, 0, 100, 100));
  tri_api.SetCropRect(Rect(0, 0, 100, 100));
  tri_api.SetOpacity(128);
  tri_api.DrawTriangle(Point(10, 10), Point(90, 10), Point(50, 90), 0.0f, 0.0f,
                       1.0f, 0.0f, 0.5f, 1.0f, Color(0xffffffff),
                       Color(0xffffffff), Color(0xffffffff));
  ASSERT_EQ(tri_api.DisplayList().size(), 3u);
  for (const Vertex& v : tri_api.DisplayList()) {
    EXPECT_EQ(v.color.A(), 128u);
  }
}

TEST(DrawAPITest, NullOrZeroDimAtlasAndNullDeviceAreSafeNoOps) {
  TestDrawAPI api;
  api.SetParentCropRect(Rect(0, 0, 100, 100));
  api.SetCropRect(Rect(0, 0, 100, 100));

  // Uninitialized DrawAPI (null atlas, device, app) must not crash.
  api.DrawRect(Rect(0, 0, 10, 10), Color(0xffffffff));
  api.DrawLine(Point(0, 0), Point(10, 10), Color(0xffffffff));
  api.DrawLine(Point(0, 0), Point(10, 10), Color(0xffffffff),
               Color(0xffffffff));
  api.DrawTriangle(Point(0, 0), Point(10, 0), Point(0, 10), Color(0xffffffff));
  api.DrawTriangle(Point(0, 0), Point(10, 0), Point(0, 10), Color(0xffffffff),
                   Color(0xffffffff), Color(0xffffffff));
  api.SetUIRenderState();
  api.SetRenderView(Rect(0, 0, 100, 100));
  api.FlushDrawBuffer();
  EXPECT_TRUE(api.DisplayList().empty());

  // Zero-dimension atlas must not divide by zero in UVTRANSLATION.
  Atlas zero_atlas(0, 0);
  api.BindAtlas(&zero_atlas);
  api.DrawRect(Rect(0, 0, 10, 10), Color(0xffffffff));
  api.DrawLine(Point(0, 0), Point(10, 10), Color(0xffffffff));
  api.DrawTriangle(Point(0, 0), Point(10, 0), Point(0, 10), Color(0xffffffff));
  EXPECT_TRUE(api.DisplayList().empty());
}

TEST(DrawAPITest, DrawAtlasElementRotatedDoesNotCullSpriteRotatingIntoCrop) {
  Atlas atlas(64, 64);
  std::vector<uint8_t> pixels(16 * 16 * 4, 255);
  const AtlasHandle handle =
      atlas.AddImage(pixels.data(), 16, 16, Rect(0, 0, 16, 16));
  ASSERT_NE(handle, 0u);

  TestDrawAPI api;
  api.BindAtlas(&atlas);
  api.SetParentCropRect(Rect(0, 0, 100, 100));
  api.SetCropRect(Rect(0, 0, 100, 100));

  // Unrotated rect [102, 112] x [20, 80] is outside crop [0, 100] x [0, 100],
  // but rotated 90 degrees around (107, 50) it spans [77, 137] x [45, 55] and
  // enters the crop rect.
  constexpr float kHalfPi = 1.5707963267948966f;
  api.DrawAtlasElementRotated(handle, Rect(102, 20, 112, 80),
                              Color(0xffffffff), kHalfPi);

  ASSERT_GE(api.DisplayList().size(), 3u);
  EXPECT_EQ(api.DisplayList().size() % 3u, 0u);
  for (const Vertex& v : api.DisplayList()) {
    EXPECT_GE(v.pos.x, -1e-4f);
    EXPECT_LE(v.pos.x, 100.0f + 1e-4f);
    EXPECT_GE(v.pos.y, -1e-4f);
    EXPECT_LE(v.pos.y, 100.0f + 1e-4f);
  }
}

TEST(DrawAPITest, ZoomToMouseCenterHandlesZeroAndNonFiniteZoomSafely) {
  Point offset(10, 20);
  int32_t izoom = 0;
  ZoomToMouseCenter(offset, izoom, 100, Point(50, 50));
  EXPECT_EQ(offset, Point(10, 20));
  EXPECT_EQ(izoom, 100);

  // Normal int32_t zoom still shifts offset around zoom center.
  ZoomToMouseCenter(offset, izoom, 200, Point(50, 50));
  EXPECT_EQ(offset, Point(-40, -30));
  EXPECT_EQ(izoom, 200);

  Point foffset(15, 25);
  float fzoom = 0.0f;
  ZoomToMouseCenter(foffset, fzoom, 2.0f, Point(100, 100));
  EXPECT_EQ(foffset, Point(15, 25));
  EXPECT_FLOAT_EQ(fzoom, 2.0f);

  // Non-finite inputs must not cause UB or corrupt offset.
  ZoomToMouseCenter(foffset, fzoom, std::numeric_limits<float>::infinity(),
                    Point(100, 100));
  EXPECT_EQ(foffset, Point(15, 25));
}

TEST(DrawAPITest, ViewportSizeAndIntersectCropRect) {
  TestDrawAPI api;
  EXPECT_EQ(api.GetViewportSize(), math::Size(0, 0));

  api.SetViewportSize(math::Size(1920, 1080));
  EXPECT_EQ(api.GetViewportSize(), math::Size(1920, 1080));

  api.SetParentCropRect(Rect(0, 0, 200, 200));
  api.SetCropRect(Rect(10, 20, 150, 160));
  api.IntersectCropRect(Rect(50, 10, 180, 100));
  EXPECT_EQ(api.GetCropRect(), Rect(50, 20, 150, 100));
}

}  // namespace
}  // namespace gui
