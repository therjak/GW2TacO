#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

import whiteboard;

namespace gui {
namespace {

class TestFontApplication : public Application {
 public:
  void InitHeadlessAtlas(int32_t width = 64, int32_t height = 64) {
    SetAtlas(std::make_unique<Atlas>(width, height));
  }
  void ResetAtlas() { SetAtlas(nullptr); }
  bool InitNullDeviceAtlas(int32_t width = 64, int32_t height = 64) {
    return InitializeAtlas(nullptr, width, height);
  }
};

bool LoadSingleGlyphFont(FontDescription& desc, int32_t xadvance) {
  constexpr int32_t kTexW = 32;
  constexpr int32_t kTexH = 32;
  std::vector<uint8_t> image(static_cast<size_t>(kTexW) * kTexH * 4, 0xFF);
  std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=65 x=0 y=0 width=8 height=10 xoffset=0 yoffset=0 xadvance=" +
      std::to_string(xadvance) + "\n";
  return desc.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt.data()),
                             static_cast<int32_t>(fnt.size()), image.data(),
                             kTexW, kTexH);
}

TEST(ApplicationFontTest, ReplacingInitialDefaultFontUpdatesDefaultPointer) {
  TestFontApplication app;
  app.InitHeadlessAtlas();

  FontDescription desc_v1;
  ASSERT_TRUE(LoadSingleGlyphFont(desc_v1, 10));
  ASSERT_TRUE(app.InitFont("regular", &desc_v1));

  Font* initial_default = app.GetDefaultFont();
  ASSERT_NE(initial_default, nullptr);
  EXPECT_EQ(initial_default, app.GetFont("regular"));
  EXPECT_EQ(initial_default->GetWidth('A'), 10);

  FontDescription desc_v2;
  ASSERT_TRUE(LoadSingleGlyphFont(desc_v2, 22));
  ASSERT_TRUE(app.InitFont("regular", &desc_v2));

  Font* updated_default = app.GetDefaultFont();
  ASSERT_NE(updated_default, nullptr);
  EXPECT_EQ(updated_default, app.GetFont("regular"));
  EXPECT_EQ(updated_default->GetWidth('A'), 22);
  // Fallback lookup for an unknown font must also resolve to the new default.
  EXPECT_EQ(app.GetFont("missing"), updated_default);
}

TEST(ApplicationFontTest,
     ReplacingExplicitlySelectedDefaultFontUpdatesDefaultPointer) {
  TestFontApplication app;
  app.InitHeadlessAtlas();

  FontDescription regular_desc;
  FontDescription bold_v1;
  FontDescription bold_v2;
  ASSERT_TRUE(LoadSingleGlyphFont(regular_desc, 10));
  ASSERT_TRUE(LoadSingleGlyphFont(bold_v1, 14));
  ASSERT_TRUE(LoadSingleGlyphFont(bold_v2, 28));

  ASSERT_TRUE(app.InitFont("regular", &regular_desc));
  ASSERT_TRUE(app.InitFont("bold", &bold_v1));
  ASSERT_TRUE(app.SetDefaultFont("bold"));
  EXPECT_EQ(app.GetDefaultFont(), app.GetFont("bold"));

  ASSERT_TRUE(app.InitFont("bold", &bold_v2));

  Font* updated_default = app.GetDefaultFont();
  ASSERT_NE(updated_default, nullptr);
  EXPECT_EQ(updated_default, app.GetFont("bold"));
  EXPECT_EQ(updated_default->GetWidth('A'), 28);
}

TEST(ApplicationFontTest, ReplacingNonDefaultFontPreservesDefaultPointer) {
  TestFontApplication app;
  app.InitHeadlessAtlas();

  FontDescription regular_desc;
  FontDescription bold_v1;
  FontDescription bold_v2;
  ASSERT_TRUE(LoadSingleGlyphFont(regular_desc, 10));
  ASSERT_TRUE(LoadSingleGlyphFont(bold_v1, 14));
  ASSERT_TRUE(LoadSingleGlyphFont(bold_v2, 28));

  ASSERT_TRUE(app.InitFont("regular", &regular_desc));
  ASSERT_TRUE(app.InitFont("bold", &bold_v1));
  Font* regular_ptr = app.GetDefaultFont();
  ASSERT_EQ(regular_ptr, app.GetFont("regular"));

  ASSERT_TRUE(app.InitFont("bold", &bold_v2));

  EXPECT_EQ(app.GetDefaultFont(), regular_ptr);
  EXPECT_EQ(app.GetDefaultFont()->GetWidth('A'), 10);
  EXPECT_EQ(app.GetFont("bold")->GetWidth('A'), 28);
}

TEST(ApplicationFontTest, FailedReplacementPreservesExistingDefaultFont) {
  TestFontApplication app;
  app.InitHeadlessAtlas();

  FontDescription regular_desc;
  ASSERT_TRUE(LoadSingleGlyphFont(regular_desc, 10));
  ASSERT_TRUE(app.InitFont("regular", &regular_desc));

  Font* original_default = app.GetDefaultFont();
  ASSERT_NE(original_default, nullptr);

  FontDescription empty_desc;
  EXPECT_FALSE(app.InitFont("regular", nullptr));
  EXPECT_FALSE(app.InitFont("regular", &empty_desc));

  EXPECT_EQ(app.GetDefaultFont(), original_default);
  EXPECT_EQ(app.GetDefaultFont()->GetWidth('A'), 10);
}

TEST(ApplicationFontTest, SetDefaultFontReturnsFalseForMissingFont) {
  TestFontApplication app;
  app.InitHeadlessAtlas();

  // Before any font is loaded, missing font must return false.
  EXPECT_FALSE(app.SetDefaultFont("missing"));
  EXPECT_EQ(app.GetDefaultFont(), nullptr);

  FontDescription regular_desc;
  ASSERT_TRUE(LoadSingleGlyphFont(regular_desc, 10));
  ASSERT_TRUE(app.InitFont("regular", &regular_desc));
  Font* regular_ptr = app.GetDefaultFont();
  ASSERT_NE(regular_ptr, nullptr);

  // Even when a default font already exists, missing font must return false
  // and leave the existing default font intact.
  EXPECT_FALSE(app.SetDefaultFont("missing"));
  EXPECT_EQ(app.GetDefaultFont(), regular_ptr);
}

TEST(ApplicationFontTest, ReplacingAtlasClearsExistingFontsBeforeDestroyingAtlas) {
  TestFontApplication app;
  app.InitHeadlessAtlas();

  FontDescription regular_desc;
  ASSERT_TRUE(LoadSingleGlyphFont(regular_desc, 10));
  ASSERT_TRUE(app.InitFont("regular", &regular_desc));
  ASSERT_NE(app.GetDefaultFont(), nullptr);

  // Replacing the atlas must destroy fonts bound to the old atlas first so
  // Font::~Font() does not dereference a destroyed Atlas*.
  app.InitHeadlessAtlas(128, 128);
  EXPECT_EQ(app.GetDefaultFont(), nullptr);
  EXPECT_EQ(app.GetFont("regular"), nullptr);

  // New fonts can be initialized against the replacement atlas.
  FontDescription updated_desc;
  ASSERT_TRUE(LoadSingleGlyphFont(updated_desc, 18));
  ASSERT_TRUE(app.InitFont("regular", &updated_desc));
  ASSERT_NE(app.GetDefaultFont(), nullptr);
  EXPECT_EQ(app.GetDefaultFont()->GetWidth('A'), 18);

  // Clearing the atlas to nullptr also clears loaded fonts safely.
  app.ResetAtlas();
  EXPECT_EQ(app.GetAtlas(), nullptr);
  EXPECT_EQ(app.GetDefaultFont(), nullptr);
  EXPECT_EQ(app.GetFont("regular"), nullptr);
}

TEST(ApplicationFontTest, FailedInitializeAtlasDoesNotLeaveHalfInitializedAtlas) {
  TestFontApplication app;
  EXPECT_EQ(app.GetAtlas(), nullptr);
  EXPECT_FALSE(app.InitNullDeviceAtlas());
  EXPECT_EQ(app.GetAtlas(), nullptr);

  // A failed re-initialization must preserve an existing valid atlas and fonts.
  app.InitHeadlessAtlas(64, 64);
  Atlas* initial_atlas_ptr = app.GetAtlas();
  ASSERT_NE(initial_atlas_ptr, nullptr);

  FontDescription regular_desc;
  ASSERT_TRUE(LoadSingleGlyphFont(regular_desc, 12));
  ASSERT_TRUE(app.InitFont("regular", &regular_desc));
  Font* regular_ptr = app.GetDefaultFont();
  ASSERT_NE(regular_ptr, nullptr);

  EXPECT_FALSE(app.InitNullDeviceAtlas());
  EXPECT_EQ(app.GetAtlas(), initial_atlas_ptr);
  EXPECT_EQ(app.GetDefaultFont(), regular_ptr);
  EXPECT_EQ(app.GetFont("regular"), regular_ptr);
}

}  // namespace
}  // namespace gui
