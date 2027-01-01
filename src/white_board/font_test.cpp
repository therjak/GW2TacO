#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

import math;
import whiteboard;

namespace gui {
namespace {

bool LoadTextFont(FontDescription& desc, const std::string& fnt_text,
                  int32_t tex_w = 32, int32_t tex_h = 32) {
  std::vector<uint8_t> image(static_cast<size_t>(tex_w) * tex_h * 4, 0xFF);
  std::string mutable_copy = fnt_text;
  return desc.LoadBMFontText(reinterpret_cast<uint8_t*>(mutable_copy.data()),
                             static_cast<int32_t>(mutable_copy.size()),
                             image.data(), tex_w, tex_h);
}

TEST(FontTest, UninitializedFontQueriesAreSafe) {
  Atlas atlas(64, 64);
  Font font(&atlas);

  EXPECT_EQ(font.GetWidth('a'), 0);
  EXPECT_EQ(font.GetWidth("abc", false, TextTransform::WBTT_NONE, true, true),
            0);
  EXPECT_EQ(font.GetOffsetX('a'), 0);
  EXPECT_EQ(font.GetOffsetY('a'), 0);
  EXPECT_EQ(font.GetOffsetX(static_cast<char>(-1)), 0);
  EXPECT_EQ(font.GetOffsetY(static_cast<char>(-128)), 0);
  EXPECT_EQ(font.WriteChar(nullptr, -5, 0, 0), 0);
  EXPECT_EQ(font.WriteChar(nullptr, 1000, 0, 0), 0);
  font.ConvertToUppercase();
}

TEST(FontTest, OutOfBoundsMissingCharAndNegativeCharDoNotReadOOB) {
  Atlas atlas(64, 64);
  FontDescription desc;
  // Only contains glyph '0' (id 48), so alphabet_size_ is 49 (< 'o' == 111).
  const std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=48 x=0 y=0 width=8 height=10 xoffset=1 yoffset=2 xadvance=9\n";
  ASSERT_TRUE(LoadTextFont(desc, fnt));

  Font font(&atlas);
  ASSERT_TRUE(font.Initialize(&desc, 'o'));

  EXPECT_EQ(font.GetWidth('0'), 9);
  EXPECT_EQ(font.GetOffsetX('0'), 1);
  EXPECT_EQ(font.GetOffsetY('0'), 2);

  // Missing glyph + out-of-bounds fallback 'o' (111 >= 49) must return 0.
  EXPECT_EQ(font.GetWidth('A'), 0);
  EXPECT_EQ(font.GetWidth("A", false, TextTransform::WBTT_NONE, true, true), 0);
  EXPECT_EQ(font.GetOffsetX('A'), 0);
  EXPECT_EQ(font.GetOffsetY('A'), 0);
  EXPECT_EQ(font.WriteChar(nullptr, 'A', 0, 0), 0);

  // Negative signed char / int must not wrap around to uint16_t OOB index.
  EXPECT_EQ(font.GetOffsetX(static_cast<char>(-10)), 0);
  EXPECT_EQ(font.GetOffsetY(static_cast<char>(-10)), 0);
  EXPECT_EQ(font.WriteChar(nullptr, -10, 0, 0), 0);
}

TEST(FontTest, ConvertToUppercaseCopiesMetricsAndDoesNotDoubleDelete) {
  Atlas atlas(64, 64);
  FontDescription desc;
  // 'A' (65) and 'a' (97), plus 0xFF (255) whose uppercase U+0178 > 255 in
  // Unicode locales.
  const std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=65 x=0 y=0 width=10 height=12 xoffset=2 yoffset=1 xadvance=12\n"
      "char id=97 x=12 y=0 width=6 height=8 xoffset=1 yoffset=4 xadvance=8\n"
      "char id=255 x=20 y=0 width=6 height=8 xoffset=1 yoffset=4 xadvance=8\n";
  ASSERT_TRUE(LoadTextFont(desc, fnt));

  {
    Font font(&atlas);
    ASSERT_TRUE(font.Initialize(&desc, 'A'));
    EXPECT_EQ(font.GetWidth('A'), 12);
    EXPECT_EQ(font.GetWidth('a'), 8);
    EXPECT_EQ(font.GetOffsetX('a'), 1);

    font.ConvertToUppercase();

    EXPECT_EQ(font.GetWidth('a'), 12);
    EXPECT_EQ(font.GetWidth('a', false), font.GetWidth('A', false));
    EXPECT_EQ(font.GetOffsetX('a'), 2);
    EXPECT_EQ(font.GetOffsetY('a'), 1);
  }
  // Destructor ran cleanly without double-deleting the shared 'A' handle.
  EXPECT_TRUE(atlas.Optimize());
}

}  // namespace
}  // namespace gui
