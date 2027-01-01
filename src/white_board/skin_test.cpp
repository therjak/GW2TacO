#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Rect;
using math::Size;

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

}  // namespace
}  // namespace gui
