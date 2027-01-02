#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "src/base/color.h"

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

TEST(FontTest, TextTransformCapitalizeAndUtf8DecodingWorkWithoutUB) {
  Atlas atlas(128, 128);
  FontDescription desc;
  // Distinct advances: ' ' (32)=5, 'H' (72)=20, 'h' (104)=10, 'I' (73)=16,
  // 'i' (105)=8, 'o' (111, missing_char)=7, U+00E9 'é' (233)=14,
  // U+2605 '★' (9733)=18.
  const std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=32 x=0 y=0 width=2 height=2 xoffset=0 yoffset=0 xadvance=5\n"
      "char id=72 x=2 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=20\n"
      "char id=73 x=6 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=16\n"
      "char id=104 x=10 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=105 x=14 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=8\n"
      "char id=111 x=18 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=7\n"
      "char id=233 x=22 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=14\n"
      "char id=9733 x=26 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=18\n";
  ASSERT_TRUE(LoadTextFont(desc, fnt));

  Font font(&atlas);
  ASSERT_TRUE(font.Initialize(&desc, 'o'));

  // WBTT_CAPITALIZE: "hi hi" -> "Hi Hi" = 20 + 8 + 5 + 20 + 8 = 61
  EXPECT_EQ(font.GetWidth("hi hi", true, TextTransform::WBTT_CAPITALIZE), 61);
  // "HI HI" -> "Hi Hi" = 61
  EXPECT_EQ(font.GetWidth("HI HI", true, TextTransform::WBTT_CAPITALIZE), 61);
  // WBTT_UPPERCASE: "hi hi" -> "HI HI" = 20 + 16 + 5 + 20 + 16 = 77
  EXPECT_EQ(font.GetWidth("hi hi", true, TextTransform::WBTT_UPPERCASE), 77);
  // WBTT_LOWERCASE: "HI HI" -> "hi hi" = 10 + 8 + 5 + 10 + 8 = 41
  EXPECT_EQ(font.GetWidth("HI HI", true, TextTransform::WBTT_LOWERCASE), 41);

  // Multi-byte UTF-8 ("é★") must decode cleanly under all transforms.
  EXPECT_EQ(font.GetWidth("\xC3\xA9\xE2\x98\x85", true,
                          TextTransform::WBTT_CAPITALIZE),
            32);
  EXPECT_EQ(font.GetWidth("\xC3\xA9\xE2\x98\x85", true,
                          TextTransform::WBTT_UPPERCASE),
            32);
  EXPECT_EQ(font.GetWidth("\xC3\xA9\xE2\x98\x85", true,
                          TextTransform::WBTT_LOWERCASE),
            32);

  // Stray continuation byte and 4-byte emoji (> U+FFFF) map to U+FFFD and
  // fall back to missing_char_ ('o', advance 7) without truncating to BMP.
  EXPECT_EQ(font.GetWidth("\x80", true, TextTransform::WBTT_NONE), 7);
  EXPECT_EQ(font.GetWidth("\xF0\x9F\x98\x80", true, TextTransform::WBTT_NONE),
            7);

  // ApplyTextTransform handles ASCII and non-ASCII bytes safely.
  const char sample[] = "hi \xFF";
  EXPECT_EQ(font.ApplyTextTransform(sample, sample, TextTransform::WBTT_CAPITALIZE),
            'H');
  EXPECT_EQ(
      font.ApplyTextTransform(sample, sample + 1, TextTransform::WBTT_CAPITALIZE),
      'i');
  EXPECT_EQ(
      font.ApplyTextTransform(sample, sample + 3, TextTransform::WBTT_UPPERCASE),
      '\xFF');
}

TEST(FontTest, LoadBMFontBinaryParsesCommonCharsAndKerningAndRejectsInvalid) {
  std::vector<uint8_t> image(32 * 32 * 4, 0xFF);
  FontDescription bad_desc;
  uint8_t bad_header[4] = {'B', 'A', 'D', 1};
  EXPECT_FALSE(bad_desc.LoadBMFontBinary(bad_header, sizeof(bad_header),
                                         image.data(), 32, 32));
  EXPECT_FALSE(bad_desc.LoadBMFontBinary(nullptr, 10, image.data(), 32, 32));

  auto append_u8 = [](std::vector<uint8_t>& buf, uint8_t v) {
    buf.push_back(v);
  };
  auto append_u16 = [](std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
  };
  auto append_i16 = [&](std::vector<uint8_t>& buf, int16_t v) {
    append_u16(buf, static_cast<uint16_t>(v));
  };
  auto append_u32 = [](std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
  };

  std::vector<uint8_t> bmf = {'B', 'M', 'F', 3};

  // Block 2: common (15 bytes)
  append_u8(bmf, 2);
  append_u32(bmf, 15);
  append_u16(bmf, 18);  // lineHeight
  append_u16(bmf, 14);  // base
  append_u16(bmf, 32);  // scaleW
  append_u16(bmf, 32);  // scaleH
  append_u16(bmf, 1);   // pages
  append_u8(bmf, 0);    // bitField
  append_u8(bmf, 0);    // alphaChnl
  append_u8(bmf, 0);    // redChnl
  append_u8(bmf, 0);    // greenChnl
  append_u8(bmf, 0);    // blueChnl

  // Block 4: chars (2 * 20 bytes = 40 bytes): 'A' (65) and 'V' (86)
  append_u8(bmf, 4);
  append_u32(bmf, 40);
  // 'A'
  append_u32(bmf, 65);
  append_u16(bmf, 0);
  append_u16(bmf, 0);
  append_u16(bmf, 8);
  append_u16(bmf, 10);
  append_i16(bmf, 0);
  append_i16(bmf, 0);
  append_i16(bmf, 10);
  append_u8(bmf, 0);
  append_u8(bmf, 15);
  // 'V'
  append_u32(bmf, 86);
  append_u16(bmf, 10);
  append_u16(bmf, 0);
  append_u16(bmf, 8);
  append_u16(bmf, 10);
  append_i16(bmf, 0);
  append_i16(bmf, 0);
  append_i16(bmf, 12);
  append_u8(bmf, 0);
  append_u8(bmf, 15);

  // Block 5: kerning (10 bytes): 'A' + 'V' -> -2
  append_u8(bmf, 5);
  append_u32(bmf, 10);
  append_u32(bmf, 65);
  append_u32(bmf, 86);
  append_i16(bmf, -2);

  FontDescription desc;
  ASSERT_TRUE(desc.LoadBMFontBinary(bmf.data(), static_cast<int32_t>(bmf.size()),
                                    image.data(), 32, 32));

  Atlas atlas(64, 64);
  Font font(&atlas);
  ASSERT_TRUE(font.Initialize(&desc, 'A'));

  EXPECT_EQ(font.GetLineHeight(), 18);
  EXPECT_EQ(font.GetBase(), 14);
  EXPECT_EQ(font.GetWidth("AV", true, TextTransform::WBTT_NONE, true, false),
            20);
  EXPECT_EQ(font.GetWidth("AV", true, TextTransform::WBTT_NONE, false, false),
            22);
  EXPECT_EQ(font.GetHeight("AV\nAV"), 36);
}

TEST(FontTest, InitializeRejectsOutOfBoundsGlyphUVs) {
  Atlas atlas(64, 64);

  // Glyph UV extending past right edge (x=28, width=8 -> x2=36 > 32).
  {
    FontDescription desc;
    const std::string fnt =
        "info face=\"Test\" size=16\n"
        "common lineHeight=16 base=12\n"
        "char id=65 x=28 y=0 width=8 height=8 xoffset=0 yoffset=0 xadvance=8\n";
    ASSERT_TRUE(LoadTextFont(desc, fnt, 32, 32));

    Font font(&atlas);
    EXPECT_FALSE(font.Initialize(&desc));
  }

  // Glyph UV extending past bottom edge (y=30, height=4 -> y2=34 > 32).
  {
    FontDescription desc;
    const std::string fnt =
        "info face=\"Test\" size=16\n"
        "common lineHeight=16 base=12\n"
        "char id=65 x=0 y=30 width=8 height=4 xoffset=0 yoffset=0 xadvance=8\n";
    ASSERT_TRUE(LoadTextFont(desc, fnt, 32, 32));

    Font font(&atlas);
    EXPECT_FALSE(font.Initialize(&desc));
  }

  // Glyph UV with negative origin.
  {
    FontDescription desc;
    const std::string fnt =
        "info face=\"Test\" size=16\n"
        "common lineHeight=16 base=12\n"
        "char id=65 x=-2 y=0 width=8 height=8 xoffset=0 yoffset=0 xadvance=8\n";
    ASSERT_TRUE(LoadTextFont(desc, fnt, 32, 32));

    Font font(&atlas);
    EXPECT_FALSE(font.Initialize(&desc));
  }
}

TEST(FontTest, XHeightAndMedianUseVerticalContentBounds) {
  constexpr int32_t kRes = 32;
  std::vector<uint8_t> image(kRes * kRes * 4, 0);
  // Paint opaque pixels for 'x' (id=120) inside UV [0, 6) x [0, 14):
  // horizontal content x in [1, 3] (span 2), vertical content y in [2, 12]
  // (span 10).
  for (int32_t y = 2; y <= 12; ++y) {
    for (int32_t x = 1; x <= 3; ++x) {
      const size_t idx = static_cast<size_t>((y * kRes + x) * 4);
      image[idx + 0] = 255;
      image[idx + 1] = 255;
      image[idx + 2] = 255;
      image[idx + 3] = 255;
    }
  }

  std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=20 base=15\n"
      "char id=120 x=0 y=0 width=6 height=14 xoffset=0 yoffset=3 xadvance=8\n";

  FontDescription desc;
  ASSERT_TRUE(desc.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt.data()),
                                  static_cast<int32_t>(fnt.size()),
                                  image.data(), kRes, kRes));

  Atlas atlas(64, 64);
  Font font(&atlas);
  ASSERT_TRUE(font.Initialize(&desc));

  // offset_x_char_ = yoffset (3) + content.y1 (2) = 5.
  // height_x_char_ = content.y2 (12) - content.y1 (2) = 10.
  // median = 5 + 10 / 2 = 10.
  EXPECT_EQ(font.GetMedian(), 10);
  EXPECT_EQ(font.GetCenterHeight(0, 40), 10);
}

TEST(FontTest, GetWidthFirstCharHackOnlyAppliesToFirstCharPerLine) {
  constexpr int32_t kRes = 32;
  std::vector<uint8_t> image(kRes * kRes * 4, 0);
  // Paint opaque pixels for 'A' (id=65) inside UV [0, 10) x [0, 10) at
  // x in [3, 7], y in [1, 8]: calculated_content_rect.x1 = 3, x2 = 7.
  for (int32_t y = 1; y <= 8; ++y) {
    for (int32_t x = 3; x <= 7; ++x) {
      const size_t idx = static_cast<size_t>((y * kRes + x) * 4);
      image[idx + 0] = 255;
      image[idx + 1] = 255;
      image[idx + 2] = 255;
      image[idx + 3] = 255;
    }
  }

  std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=65 x=0 y=0 width=10 height=10 xoffset=0 yoffset=0 xadvance=10\n";

  FontDescription desc;
  ASSERT_TRUE(desc.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt.data()),
                                  static_cast<int32_t>(fnt.size()),
                                  image.data(), kRes, kRes));

  Atlas atlas(64, 64);
  Font font(&atlas);
  ASSERT_TRUE(font.Initialize(&desc));

  // Without firstCharHack (AdvanceLastChar=false):
  // 'A' -> 7; "AAA" -> 10 + 10 + 7 = 27.
  EXPECT_EQ(font.GetWidth("AAA", false, TextTransform::WBTT_NONE, true, false),
            27);

  // With firstCharHack=true (AdvanceLastChar=false):
  // Subtracts x1 (3) ONLY for the first character on each line: 27 - 3 = 24.
  EXPECT_EQ(font.GetWidth("AAA", false, TextTransform::WBTT_NONE, true, true),
            24);
  EXPECT_EQ(
      font.GetWidth("AA\nAAA", false, TextTransform::WBTT_NONE, true, true),
      24);
}

TEST(FontTest, LoadBMFontTextSkipsBlankLinesAndOutOfRangeIds) {
  constexpr int32_t kRes = 32;
  std::vector<uint8_t> image(kRes * kRes * 4, 255);

  // Includes blank lines between sections, a non-BMP char id (0x10041, which
  // would alias 'A' = 65 if truncated before range-checking), a negative char
  // id, and an out-of-range kerning pair (0x10041, 66) that would alias
  // ('A', 'B') if truncated.
  std::string fnt =
      "info face=\"Test\" size=16\n"
      "\n"
      "common lineHeight=16 base=12\n"
      "\r\n"
      "char id=65 x=0 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=65601 x=0 y=0 width=8 height=12 xoffset=0 yoffset=0 "
      "xadvance=99\n"
      "char id=-1 x=0 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=77\n"
      "\n"
      "char id=66 x=8 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=12\n"
      "\n"
      "kerning first=65 second=66 amount=-2\n"
      "kerning first=65601 second=66 amount=50\n"
      "kerning first=-5 second=66 amount=50\n";

  FontDescription desc;
  ASSERT_TRUE(desc.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt.data()),
                                  static_cast<int32_t>(fnt.size()),
                                  image.data(), kRes, kRes));

  Atlas atlas(64, 64);
  Font font(&atlas);
  ASSERT_TRUE(font.Initialize(&desc));

  // 'A' (advance 10) + kerning (-2) + 'B' (advance 12) = 20.
  // If blank lines stopped parsing, 'B' and kerning would be missing.
  // If non-BMP IDs were truncated, 'A' would have advance 99 or kerning +50.
  EXPECT_EQ(font.GetWidth("AB", true, TextTransform::WBTT_NONE, true), 20);
}

TEST(FontTest, ZeroSizeSpaceGlyphPreservesAdvanceInsteadOfMissingCharFallback) {
  constexpr int32_t kRes = 32;
  std::vector<uint8_t> image(kRes * kRes * 4, 255);

  // Standard BMFont space glyph has width=0 height=0 xadvance=5, while fallback
  // 'o' (id=111) has xadvance=11.
  std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=32 x=0 y=0 width=0 height=0 xoffset=0 yoffset=0 xadvance=5\n"
      "char id=65 x=0 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=111 x=8 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=11\n";

  FontDescription desc;
  ASSERT_TRUE(desc.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt.data()),
                                  static_cast<int32_t>(fnt.size()),
                                  image.data(), kRes, kRes));

  Atlas atlas(64, 64);
  Font font(&atlas);
  ASSERT_TRUE(font.Initialize(&desc));

  // 'A' (10) + ' ' (5) + 'A' (10) = 25 (would be 31 if space fell back to 'o').
  EXPECT_EQ(font.GetWidth(" ", true), 5);
  EXPECT_EQ(font.GetWidth("A A", true), 25);

  // WriteChar for a zero-size glyph advances without crashing or drawing.
  DrawAPI api;
  EXPECT_EQ(font.WriteChar(&api, ' ', 0, 0, Color(0xffffffff)), 5);
}

TEST(FontTest, ReinitializeClearsStaleStateAndDuplicateOrFailedGlyphsCleanUp) {
  constexpr int32_t kRes = 32;
  std::vector<uint8_t> image(kRes * kRes * 4, 255);

  // First font: has 'A', 'B', 'x' (id=120), and kerning AB=-4.
  std::string fnt1 =
      "info face=\"First\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=65 x=0 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=66 x=8 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=12\n"
      "char id=120 x=16 y=0 width=8 height=10 xoffset=0 yoffset=2 xadvance=9\n"
      "kerning first=65 second=66 amount=-4\n";

  FontDescription desc1;
  ASSERT_TRUE(desc1.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt1.data()),
                                   static_cast<int32_t>(fnt1.size()),
                                   image.data(), kRes, kRes));

  Atlas atlas(64, 64);
  Font font(&atlas);
  ASSERT_TRUE(font.Initialize(&desc1));
  EXPECT_EQ(font.GetWidth("AB", true), 18);  // 10 - 4 + 12
  const math::Point centered1 = font.GetTextPosition(
      "A", math::Rect(0, 0, 100, 100), TextAlignmentX::WBTA_LEFT,
      TextAlignmentY::WBTA_CENTERY, TextTransform::WBTT_NONE);
  EXPECT_LT(centered1.y, 50);

  // Second font: duplicate 'A' glyph ID (must replace prior handle cleanly),
  // no 'x' glyph, and no kerning.
  std::string fnt2 =
      "info face=\"Second\" size=16\n"
      "common lineHeight=20 base=14\n"
      "char id=65 x=0 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=65 x=8 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=15\n"
      "char id=66 x=16 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=12\n";

  FontDescription desc2;
  ASSERT_TRUE(desc2.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt2.data()),
                                   static_cast<int32_t>(fnt2.size()),
                                   image.data(), kRes, kRes));

  ASSERT_TRUE(font.Initialize(&desc2));
  // Stale kerning (-4) and 'x'-height metrics must be cleared; duplicate 'A'
  // uses advance 15.
  EXPECT_EQ(font.GetWidth("AB", true), 27);
  const math::Point centered2 = font.GetTextPosition(
      "A", math::Rect(0, 0, 100, 100), TextAlignmentX::WBTA_LEFT,
      TextAlignmentY::WBTA_CENTERY, TextTransform::WBTT_NONE);
  EXPECT_EQ(centered2.y, 50);

  // Mid-loop OOB UV failure must roll back partially populated alphabet_.
  std::string bad_fnt =
      "info face=\"Bad\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=65 x=0 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=66 x=28 y=0 width=10 height=12 xoffset=0 yoffset=0 xadvance=12\n";

  FontDescription bad_desc;
  ASSERT_TRUE(bad_desc.LoadBMFontText(
      reinterpret_cast<uint8_t*>(bad_fnt.data()),
      static_cast<int32_t>(bad_fnt.size()), image.data(), kRes, kRes));

  EXPECT_FALSE(font.Initialize(&bad_desc));
  EXPECT_EQ(font.GetWidth("A", true), 0);
}

TEST(FontTest, LoadBMFontTextRejectsOverflowingOrNegativeGlyphRects) {
  constexpr int32_t kRes = 32;
  std::vector<uint8_t> image(kRes * kRes * 4, 255);

  std::string overflow_fnt =
      "info face=\"Overflow\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=65 x=2147483640 y=0 width=100 height=12 xoffset=0 yoffset=0 "
      "xadvance=10\n";
  FontDescription desc;
  EXPECT_FALSE(desc.LoadBMFontText(
      reinterpret_cast<uint8_t*>(overflow_fnt.data()),
      static_cast<int32_t>(overflow_fnt.size()), image.data(), kRes, kRes));

  std::string negative_fnt =
      "info face=\"Negative\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=65 x=0 y=0 width=-5 height=12 xoffset=0 yoffset=0 xadvance=10\n";
  EXPECT_FALSE(desc.LoadBMFontText(
      reinterpret_cast<uint8_t*>(negative_fnt.data()),
      static_cast<int32_t>(negative_fnt.size()), image.data(), kRes, kRes));
}

TEST(FontTest, GetWidthAndWriteRespectStringViewBoundsAndEmbeddedNuls) {
  Atlas atlas(128, 128);
  FontDescription desc;
  // 'A' (65)=10, 'B' (66)=12, 'o' (111, fallback)=7, U+00E9 'é' (233)=14.
  const std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=65 x=0 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=66 x=4 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=12\n"
      "char id=111 x=8 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=7\n"
      "char id=233 x=12 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=14\n";
  ASSERT_TRUE(LoadTextFont(desc, fnt));

  Font font(&atlas);
  ASSERT_TRUE(font.Initialize(&desc, 'o'));

  // Non-NUL-terminated slice into a larger string must stop at slice.size().
  const std::string backing = "AB\xC3\xA9" "BB";  // "ABéBB"
  const std::string_view ab_slice(backing.data(), 2);
  EXPECT_EQ(font.GetWidth(ab_slice, true), 22);
  EXPECT_EQ(font.Write(nullptr, ab_slice, 0, 0), 22);

  // Slice cutting off a multi-byte UTF-8 sequence before its continuation byte
  // (0xA9 is still in backing right after the slice) must NOT read past end.
  const std::string_view truncated_utf8(backing.data(), 3);  // "AB\xC3"
  EXPECT_EQ(font.GetWidth(truncated_utf8, true), 10 + 12 + 7);
  EXPECT_EQ(font.Write(nullptr, truncated_utf8, 0, 0), 10 + 12 + 7);

  // Embedded NUL byte must not prematurely truncate the string_view.
  const char embedded_nul_buf[] = {'A', '\0', 'B'};
  const std::string_view with_nul(embedded_nul_buf, sizeof(embedded_nul_buf));
  EXPECT_EQ(font.GetWidth(with_nul, true), 10 + 7 + 12);
  EXPECT_EQ(font.Write(nullptr, with_nul, 0, 0), 10 + 7 + 12);
}

}  // namespace
}  // namespace gui
