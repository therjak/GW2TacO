#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Rect;

class TestGuiItemApplication : public Application {
 public:
  void InitHeadlessRoot(const Rect& bounds = Rect(0, 0, 800, 600)) {
    SetRoot(Root::Create(bounds));
  }
};

class TestGuiItem : public Widget {
 public:
  std::vector<std::string> CallExplode(std::string_view value) {
    return ExplodeValueWithoutSplittingParameters(value);
  }

  void CallDrawBorder(DrawAPI* api) { DrawBorder(api); }
};

TEST(GuiItemTest, ExplodeValueHandlesEmptyAndTrailingWhitespaceWithoutOOB) {
  TestGuiItem item;

  EXPECT_TRUE(item.CallExplode("").empty());
  EXPECT_TRUE(item.CallExplode("   \t\n  ").empty());

  const auto tokens = item.CallExplode("  #fff rgba(1, 2, 3, 255)   ");
  ASSERT_EQ(tokens.size(), 2u);
  EXPECT_EQ(tokens[0], "#fff");
  EXPECT_EQ(tokens[1], "rgba(1, 2, 3, 255)");
}

TEST(GuiItemTest, ExplodeValueTracksLeadingAndNestedParenthesesCorrectly) {
  TestGuiItem item;

  // A token starting with '(' must not double-count bracket depth and swallow
  // subsequent tokens.
  const auto tokens = item.CallExplode("(a b) c (d (e f)) g");
  ASSERT_EQ(tokens.size(), 4u);
  EXPECT_EQ(tokens[0], "(a b)");
  EXPECT_EQ(tokens[1], "c");
  EXPECT_EQ(tokens[2], "(d (e f))");
  EXPECT_EQ(tokens[3], "g");
}

TEST(GuiItemTest, DrawBorderRestoresPreviousCropRect) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto item_owner = std::make_unique<TestGuiItem>();
  item_owner->Initialize(app.GetRoot(), Rect(100, 100, 200, 200));
  TestGuiItem* item = item_owner.get();
  app.GetRoot()->AddChild(std::move(item_owner));

  DrawAPI api;
  api.SetParentCropRect(Rect(0, 0, 800, 600));
  const Rect initial_crop(50, 60, 400, 300);
  api.SetCropRect(initial_crop);
  ASSERT_EQ(api.GetCropRect(), initial_crop);

  item->CallDrawBorder(&api);

  EXPECT_EQ(api.GetCropRect(), initial_crop);
}

}  // namespace
}  // namespace gui
