#include <gtest/gtest.h>

#include <cmath>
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

}  // namespace
}  // namespace gui
