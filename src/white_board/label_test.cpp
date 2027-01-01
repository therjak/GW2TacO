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

class TestLabelApplication : public Application {
 public:
  void InitHeadlessRoot(const Rect& bounds = Rect(0, 0, 800, 600)) {
    SetRoot(Root::Create(bounds));
  }

  void InitHeadlessAtlas(int32_t width = 64, int32_t height = 64) {
    SetAtlas(std::make_unique<Atlas>(width, height));
  }
};

bool LoadSimpleFont(FontDescription& desc) {
  constexpr int32_t kTexW = 32;
  constexpr int32_t kTexH = 32;
  std::vector<uint8_t> image(static_cast<size_t>(kTexW) * kTexH * 4, 0xFF);
  std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=20 base=15\n"
      "char id=65 x=0 y=0 width=8 height=10 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=66 x=8 y=0 width=8 height=10 xoffset=0 yoffset=0 xadvance=12\n";
  return desc.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt.data()),
                             static_cast<int32_t>(fnt.size()), image.data(),
                             kTexW, kTexH);
}

TEST(LabelTest, TextGetterSetterAndMouseTransparency) {
  TestLabelApplication app;
  app.InitHeadlessRoot();

  Label* label = Label::Create(app.GetRoot(), Rect(10, 10, 110, 40), "Hello");
  EXPECT_EQ(label->GetType(), "label");
  EXPECT_EQ(label->GetText(), "Hello");
  EXPECT_TRUE(label->IsMouseTransparent(Point(5, 5), WBM_MOUSEMOVE));
  EXPECT_TRUE(label->IsMouseTransparent(Point(5, 5), WBM_LEFTBUTTONDOWN));

  label->SetText("World");
  EXPECT_EQ(label->GetText(), "World");
}

TEST(LabelTest, GetContentSizeTracksTextAndFontMetrics) {
  TestLabelApplication app;
  app.InitHeadlessRoot();
  app.InitHeadlessAtlas();

  Label* label = Label::Create(app.GetRoot(), Rect(0, 0, 100, 30), "AB");
  // Without a font, GetContentSize safely returns (0, 0).
  EXPECT_EQ(label->GetContentSize(), Size(0, 0));

  FontDescription desc;
  ASSERT_TRUE(LoadSimpleFont(desc));
  ASSERT_TRUE(app.InitFont("default", &desc));

  const Size short_size = label->GetContentSize();
  EXPECT_GT(short_size.x, 0);
  EXPECT_EQ(short_size.y, 20);

  label->SetText("ABAB");
  const Size longer_size = label->GetContentSize();
  EXPECT_GT(longer_size.x, short_size.x);
  EXPECT_EQ(longer_size.y, 20);
}

}  // namespace
}  // namespace gui
