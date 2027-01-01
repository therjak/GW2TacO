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
  void CallSetChildAsTopmost(int32_t index) { SetChildAsTopmost(index); }
  void CallSetChildAsBottommost(int32_t index) { SetChildAsBottommost(index); }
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

TEST(GuiItemTest, SetChildAsBottommostAndTopmostReorderAndBoundsCheck) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto container_owner = std::make_unique<TestGuiItem>();
  container_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestGuiItem* container = container_owner.get();
  app.GetRoot()->AddChild(std::move(container_owner));

  auto make_child = [&]() {
    auto child = std::make_unique<TestGuiItem>();
    child->Initialize(container, Rect(0, 0, 50, 50));
    Widget* raw = child.get();
    container->AddChild(std::move(child));
    return raw;
  };

  Widget* a = make_child();
  Widget* b = make_child();
  Widget* c = make_child();

  // Move last child to bottommost: [a, b, c] -> [c, a, b]
  c->SetBottommost();
  EXPECT_EQ(container->GetChild(0), c);
  EXPECT_EQ(container->GetChild(1), a);
  EXPECT_EQ(container->GetChild(2), b);

  // Move middle child to bottommost: [c, a, b] -> [a, c, b]
  a->SetBottommost();
  EXPECT_EQ(container->GetChild(0), a);
  EXPECT_EQ(container->GetChild(1), c);
  EXPECT_EQ(container->GetChild(2), b);

  // Move bottommost child to topmost: [a, c, b] -> [c, b, a]
  a->SetTopmost();
  EXPECT_EQ(container->GetChild(0), c);
  EXPECT_EQ(container->GetChild(1), b);
  EXPECT_EQ(container->GetChild(2), a);

  // Out-of-bounds indices must safely no-op.
  container->CallSetChildAsBottommost(-1);
  container->CallSetChildAsBottommost(3);
  container->CallSetChildAsTopmost(-1);
  container->CallSetChildAsTopmost(3);
  EXPECT_EQ(container->GetChild(0), c);
  EXPECT_EQ(container->GetChild(1), b);
  EXPECT_EQ(container->GetChild(2), a);
}

class TestBasePanel : public GuiType<"basepanel", Widget> {};
class TestDerivedPanel : public GuiType<"derivedpanel", TestBasePanel> {};

TEST(GuiItemTest, GuiTypeInstanceOfWalksIntermediateParentClasses) {
  TestDerivedPanel panel;

  EXPECT_EQ(panel.GetType(), "derivedpanel");
  EXPECT_TRUE(panel.InstanceOf("derivedpanel"));
  EXPECT_TRUE(panel.InstanceOf("basepanel"));
  EXPECT_TRUE(panel.InstanceOf("guiitem"));
  EXPECT_FALSE(panel.InstanceOf("button"));
}

}  // namespace
}  // namespace gui
