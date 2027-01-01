#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

import whiteboard;

namespace gui {
namespace {

class TestGuiItem : public Widget {
 public:
  std::vector<std::string> CallExplode(std::string_view value) {
    return ExplodeValueWithoutSplittingParameters(value);
  }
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

}  // namespace
}  // namespace gui
