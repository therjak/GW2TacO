#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Point;
using math::Rect;
using math::Size;

class TestSkinDrawAPI : public DrawAPI {
 public:
  void BindAtlas(Atlas* atlas) { SetAtlas(atlas); }
  const std::vector<Vertex>& DisplayList() const { return GetDisplayList(); }
};

TEST(SkinTest, AddElementRegistersUpdatesAndResolvesIds) {
  Skin skin;
  EXPECT_EQ(skin.GetElementID("missing"), 0xffffffffu);
  EXPECT_EQ(skin.GetElement(0xffffffffu), nullptr);

  skin.AddElement("bg", 42, SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH,
                  SkinElementBehavior::WB_SKINBEHAVIOR_TILE);
  const SkinElementId id = skin.GetElementID("bg");
  ASSERT_NE(id, 0xffffffffu);

  SkinElement* elem = skin.GetElement(id);
  ASSERT_NE(elem, nullptr);
  EXPECT_EQ(elem->GetHandle(), 42);
  EXPECT_EQ(elem->GetBehavior(0), SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH);
  EXPECT_EQ(elem->GetBehavior(1), SkinElementBehavior::WB_SKINBEHAVIOR_TILE);

  // Re-adding an element with the same name updates it in place.
  skin.AddElement("bg", 99, SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT,
                  SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH);
  EXPECT_EQ(skin.GetElementID("bg"), id);
  elem = skin.GetElement(id);
  ASSERT_NE(elem, nullptr);
  EXPECT_EQ(elem->GetHandle(), 99);
  EXPECT_EQ(elem->GetBehavior(0),
            SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT);
  EXPECT_EQ(elem->GetBehavior(1), SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH);
}

TEST(SkinTest, AddMosaicParsesHighBitArgbColorsAndIgnoresMalformed) {
  Skin skin;
  skin.AddElement("tile", 1, SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH,
                  SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH);

  // 8-digit ARGB >= 0x80000000 (e.g. ffffffff) and malformed numeric values
  // must not throw std::out_of_range / std::invalid_argument.
  Mosaic* m = skin.AddMosaic(
      "test_mosaic",
      "tile(top:1; left:2; width:10; height:10; color:ffffffff) "
      "tile(top:bad; width:; height:999999999999; color:nothex)",
      0, 0, 0, 0);
  ASSERT_NE(m, nullptr);
  EXPECT_NE(skin.GetElementID("test_mosaic"), 0xffffffffu);
}

TEST(SkinTest, AddMosaicPointersRemainStableAcrossManyInsertions) {
  Skin skin;
  skin.AddElement("tile", 1, SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH,
                  SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH);

  constexpr int kCount = 128;
  std::vector<Mosaic*> ptrs;
  ptrs.reserve(kCount);
  for (int i = 0; i < kCount; ++i) {
    const std::string name = "mosaic_" + std::to_string(i);
    Mosaic* m = skin.AddMosaic(name, "tile(top:0; left:0; width:4; height:4)");
    ASSERT_NE(m, nullptr);
    ptrs.push_back(m);
  }

  for (int i = 0; i < kCount; ++i) {
    const std::string name = "mosaic_" + std::to_string(i);
    EXPECT_EQ(ptrs[i]->GetName(), name);
    // Re-adding an existing name must return the exact same stable pointer.
    EXPECT_EQ(skin.AddMosaic(name, ""), ptrs[i]);
    EXPECT_NE(skin.GetElementID(name), 0xffffffffu);
  }
}

TEST(SkinTest, PositionDescriptorResolvesPixelsRelativeMarginsAndAutoSize) {
  PositionDescriptor desc;
  desc.SetMetric(PositionType::WB_MARGIN_LEFT, MetricType::WB_PIXELS, 10.0f);
  desc.SetMetric(PositionType::WB_MARGIN_TOP, MetricType::WB_RELATIVE, 0.25f);
  desc.SetMetric(PositionType::WB_WIDTH, MetricType::WB_RELATIVE, 0.5f);
  desc.SetMetric(PositionType::WB_HEIGHT, MetricType::WB_PIXELS, 40.0f);

  EXPECT_TRUE(desc.IsWidthSet());
  EXPECT_TRUE(desc.IsHeightSet());
  EXPECT_FALSE(desc.IsAutoResizer());

  const Rect pos =
      desc.GetPosition(Size(200, 100), Size(50, 20), Rect(0, 0, 10, 10));
  EXPECT_EQ(pos, Rect(10, 25, 110, 65));

  // Auto-size uses ContentSize for that axis.
  desc.SetAutoSize(PositionType::WB_WIDTH);
  EXPECT_TRUE(desc.IsAutoResizer());
  const Rect auto_pos =
      desc.GetPosition(Size(200, 100), Size(75, 20), Rect(0, 0, 10, 10));
  EXPECT_EQ(auto_pos.Width(), 75);
}

TEST(SkinTest, PositionDescriptorGetPaddingAccountsForBorders) {
  PositionDescriptor desc;
  desc.SetMetric(PositionType::WB_PADDING_LEFT, MetricType::WB_PIXELS, 5.0f);
  desc.SetMetric(PositionType::WB_PADDING_TOP, MetricType::WB_PIXELS, 6.0f);
  desc.SetMetric(PositionType::WB_PADDING_RIGHT, MetricType::WB_PIXELS, 7.0f);
  desc.SetMetric(PositionType::WB_PADDING_BOTTOM, MetricType::WB_PIXELS, 8.0f);

  const Rect client = desc.GetPadding(Size(100, 80), Rect(1, 2, 3, 4));
  EXPECT_EQ(client, Rect(6, 8, 90, 68));
}

TEST(SkinTest, PositionDescriptorPixelsAnchorsSidesCorrectly) {
  PositionDescriptorPixels desc;
  desc.SetValue(PositionType::WB_MARGIN_LEFT, 4);
  desc.SetValue(PositionType::WB_MARGIN_RIGHT, 6);
  desc.SetValue(PositionType::WB_MARGIN_TOP, 3);
  desc.SetValue(PositionType::WB_HEIGHT, 20);

  EXPECT_EQ(desc.GetPosition(Size(100, 80)), Rect(4, 3, 94, 23));
}

TEST(SkinTest, MosaicImageRenderPreservesNarrowerActiveCropRect) {
  Atlas atlas(64, 64);
  std::vector<uint8_t> pixels(8 * 8 * 4, 0xFF);
  const AtlasHandle h = atlas.AddImage(pixels.data(), 8, 8, Rect(0, 0, 8, 8));
  ASSERT_NE(h, 0);

  MosaicImage image;
  image.SetHandle(h);
  image.SetPositionValue(PositionType::WB_MARGIN_LEFT, 0);
  image.SetPositionValue(PositionType::WB_MARGIN_TOP, 0);
  image.SetPositionValue(PositionType::WB_MARGIN_RIGHT, 0);
  image.SetPositionValue(PositionType::WB_MARGIN_BOTTOM, 0);
  image.SetStretching(0, true);
  image.SetStretching(1, true);

  TestSkinDrawAPI api;
  api.BindAtlas(&atlas);
  api.SetParentCropRect(Rect(0, 0, 400, 400));
  const Rect narrow_crop(50, 60, 120, 130);
  api.SetCropRect(narrow_crop);
  api.SetOffset(Point(0, 0));

  image.Render(&api, Rect(0, 0, 200, 200));

  const auto& vertices = api.DisplayList();
  ASSERT_EQ(vertices.size(), 4u);
  for (const Vertex& v : vertices) {
    EXPECT_GE(v.pos.x, 50.0f);
    EXPECT_LE(v.pos.x, 120.0f);
    EXPECT_GE(v.pos.y, 60.0f);
    EXPECT_LE(v.pos.y, 130.0f);
  }
  EXPECT_EQ(api.GetCropRect(), narrow_crop);

  // Null DrawAPI must be a safe no-op.
  image.Render(nullptr, Rect(0, 0, 200, 200));
}

TEST(SkinTest, NullDrawApiIsSafeForSkinElementAndSkinMethods) {
  Skin skin;
  skin.AddElement("tile", 1, SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT,
                  SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT);
  const SkinElementId id = skin.GetElementID("tile");
  ASSERT_NE(id, 0xffffffffu);

  SkinElement* elem = skin.GetElement(id);
  ASSERT_NE(elem, nullptr);
  elem->Render(nullptr, Rect(0, 0, 10, 10));
  EXPECT_EQ(elem->GetElementSize(nullptr), Size(0, 0));

  skin.RenderElement(nullptr, id, Rect(0, 0, 10, 10));
  skin.RenderElement(nullptr, "tile", Rect(0, 0, 10, 10));
  EXPECT_EQ(skin.GetElementSize(nullptr, id), Size(0, 0));
}

TEST(SkinTest, OutOfRangeAxisAndSideAreIgnoredSafely) {
  SkinElement elem;
  elem.SetBehavior(0, SkinElementBehavior::WB_SKINBEHAVIOR_TILE);
  elem.SetBehavior(-1, SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH);
  elem.SetBehavior(2, SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH);
  EXPECT_EQ(elem.GetBehavior(0), SkinElementBehavior::WB_SKINBEHAVIOR_TILE);
  EXPECT_EQ(elem.GetBehavior(-1),
            SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT);
  EXPECT_EQ(elem.GetBehavior(2),
            SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT);

  MosaicImage img;
  img.SetTiling(-1, true);
  img.SetTiling(2, true);
  img.SetStretching(-1, true);
  img.SetStretching(2, true);

  Mosaic mosaic;
  mosaic.SetOverShoot(static_cast<RectSide>(99), 5);

  MetricValue metric;
  metric.SetMetric(MetricType::WB_PIXELS, 12.0f);
  metric.SetMetric(static_cast<MetricType>(99), 42.0f);
  EXPECT_FLOAT_EQ(metric.GetValue(100.0f, 0), 12.0f);
}

TEST(SkinTest, LoadSkinValidatesElementBehaviorAttributes) {
  class TestSkinApp : public Application {
   public:
    void InitHeadlessAtlas() { SetAtlas(std::make_unique<Atlas>(64, 64)); }
  };

  TestSkinApp app;
  app.InitHeadlessAtlas();

  // Valid 1x1 RGBA PNG encoded in base64.
  constexpr const char* kOneByOnePngBase64 =
      "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGA"
      "hKmMIQAAAABJRU5ErkJggg==";

  const std::string xml =
      std::string("<whiteboardskin><image image=\"") + kOneByOnePngBase64 +
      "\">"
      "<element name=\"missing_beh\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\" />"
      "<element name=\"invalid_beh\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\" "
      "x-behavior=\"99\" y-behavior=\"-1\" />"
      "<element name=\"non_numeric\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\" "
      "x-behavior=\"abc\" y-behavior=\"\" />"
      "<element name=\"valid_beh\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\" "
      "x-behavior=\"1\" y-behavior=\"2\" />"
      "</image></whiteboardskin>";

  ASSERT_TRUE(app.LoadSkin(xml));
  Skin* skin = app.GetSkin();
  ASSERT_NE(skin, nullptr);

  auto expect_behavior = [&](std::string_view name, SkinElementBehavior ex,
                             SkinElementBehavior ey) {
    const SkinElementId id = skin->GetElementID(name);
    ASSERT_NE(id, 0xffffffffu) << name;
    SkinElement* elem = skin->GetElement(id);
    ASSERT_NE(elem, nullptr) << name;
    EXPECT_EQ(elem->GetBehavior(0), ex) << name;
    EXPECT_EQ(elem->GetBehavior(1), ey) << name;
  };

  expect_behavior("missing_beh",
                  SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT,
                  SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT);
  expect_behavior("invalid_beh",
                  SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT,
                  SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT);
  expect_behavior("non_numeric",
                  SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT,
                  SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT);
  expect_behavior("valid_beh", SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH,
                  SkinElementBehavior::WB_SKINBEHAVIOR_TILE);
}

}  // namespace
}  // namespace gui
