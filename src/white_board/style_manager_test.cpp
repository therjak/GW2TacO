#include <gtest/gtest.h>

#include <memory>
#include <utility>
#include <vector>

#include "src/base/color.h"

import math;
import whiteboard;

namespace gui {
namespace {

using math::Rect;

class TestStyleApplication : public Application {
 public:
  void InitHeadlessRoot(const Rect& bounds = Rect(0, 0, 800, 600)) {
    SetRoot(Root::Create(bounds));
  }
};

class TestBasePanel : public GuiType<"basepanel", Widget> {};
class TestDerivedPanel : public GuiType<"derivedpanel", TestBasePanel> {};

TEST(StyleManagerTest, AppliesRulesInDeclarationOrder) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  // Derived panel matches both "basepanel" and "derivedpanel". Later rules must
  // deterministically override earlier rules regardless of hash order, and a
  // widget without CSS position rules must keep its programmatic bounds.
  ASSERT_TRUE(app.LoadCSS(R"(
    basepanel { border: 1px; }
    basepanel:active { background: #112233; }
    derivedpanel { border: 4px; background-color: none; }
  )"));

  auto panel_ptr = std::make_unique<TestDerivedPanel>();
  const Rect initial_bounds(120, 80, 420, 380);
  panel_ptr->Initialize(app.GetRoot(), initial_bounds);
  TestDerivedPanel* panel = panel_ptr.get();
  app.GetRoot()->AddChild(std::move(panel_ptr));

  panel->ReapplyStyles();

  EXPECT_EQ(panel->GetPosition(), initial_bounds);
  EXPECT_EQ(panel->GetBorderSizes(), Rect(4, 4, 4, 4));
  EXPECT_EQ(panel->GetDisplayDescriptor().GetValue(WB_STATE_ACTIVE,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            0);
}

TEST(StyleManagerTest, StripsUnclosedAndSlashStarSlashCommentsSafely) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  // 1. /*/ must not prematurely close a comment (border: 9px is still inside
  //    the comment).
  // 2. Unclosed /* at EOF must be stripped without throwing std::out_of_range.
  ASSERT_TRUE(app.LoadCSS(R"(
    /* normal comment */
    basepanel { border: 2px; }
    /*/ basepanel { border: 9px; } */
    /* unclosed comment at end of file
    basepanel { border: 7px; }
  )"));

  auto panel_ptr = std::make_unique<TestBasePanel>();
  panel_ptr->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  TestBasePanel* panel = panel_ptr.get();
  app.GetRoot()->AddChild(std::move(panel_ptr));

  panel->ReapplyStyles();

  EXPECT_EQ(panel->GetBorderSizes(), Rect(2, 2, 2, 2));
}

TEST(StyleManagerTest, HandlesEmptyTrailingCommaAndColonOnlySelectors) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  ASSERT_TRUE(app.LoadCSS(R"(
    { border: 9px; }
    : { border: 8px; }
    ::: { border: 7px; }
    basepanel, , { border: 3px; }
    :hover { border-color: #112233; }
  )"));

  auto panel_ptr = std::make_unique<TestBasePanel>();
  panel_ptr->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  TestBasePanel* panel = panel_ptr.get();
  app.GetRoot()->AddChild(std::move(panel_ptr));

  panel->ReapplyStyles();

  EXPECT_EQ(panel->GetBorderSizes(), Rect(3, 3, 3, 3));
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_HOVER,
                                                   WB_ITEM_BORDERCOLOR),
            Color(0xff112233));
}

TEST(StyleManagerTest, CssItemClassManipulationAndSelectorMatching) {
  TestDerivedPanel panel;
  panel.SetID("hero");
  panel.AddClass("primary");
  panel.AddClass("primary");  // Duplicate add should not create two entries.
  panel.AddClass("highlighted");

  EXPECT_EQ(panel.GetID(), "hero");
  EXPECT_TRUE(panel.HasClass("primary"));
  EXPECT_TRUE(panel.HasClass("highlighted"));
  EXPECT_FALSE(panel.HasClass("missing"));
  EXPECT_EQ(panel.GetClassString(), "primary highlighted");

  panel.ToggleClass("highlighted");
  EXPECT_FALSE(panel.HasClass("highlighted"));
  panel.ToggleClass("highlighted");
  EXPECT_TRUE(panel.HasClass("highlighted"));
  panel.RemoveClass("primary");
  EXPECT_FALSE(panel.HasClass("primary"));

  EXPECT_TRUE(panel.IsFitForSelector("*"));
  EXPECT_TRUE(panel.IsFitForSelector("#hero"));
  EXPECT_FALSE(panel.IsFitForSelector("#other"));
  EXPECT_TRUE(panel.IsFitForSelector(".highlighted"));
  EXPECT_FALSE(panel.IsFitForSelector(".primary"));
  EXPECT_TRUE(panel.IsFitForSelector("derivedpanel"));
  EXPECT_TRUE(panel.IsFitForSelector("basepanel"));
  EXPECT_FALSE(panel.IsFitForSelector("button"));
}

TEST(StyleManagerTest, GetElementsBySelectorAndInlineDeclarationsWork) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto container_ptr = std::make_unique<TestBasePanel>();
  container_ptr->AddClass("outer");
  container_ptr->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestBasePanel* container = container_ptr.get();
  app.GetRoot()->AddChild(std::move(container_ptr));

  auto child_ptr = std::make_unique<TestDerivedPanel>();
  child_ptr->SetID("target");
  child_ptr->AddClass("inner");
  child_ptr->Initialize(container, Rect(0, 0, 50, 50));
  TestDerivedPanel* child = child_ptr.get();
  container->AddChild(std::move(child_ptr));

  const auto by_descendant =
      StyleManager::GetElementsBySelector(app.GetRoot(), ".outer .inner");
  ASSERT_EQ(by_descendant.size(), 1u);
  EXPECT_EQ(by_descendant[0], child);

  const auto by_id =
      StyleManager::GetElementsBySelector(app.GetRoot(), "#target");
  ASSERT_EQ(by_id.size(), 1u);
  EXPECT_EQ(by_id[0], child);

  StyleManager::ApplyStylesFromDeclarations(
      child, "border: 5px; border-color: #224466;");
  EXPECT_EQ(child->GetBorderSizes(), Rect(5, 5, 5, 5));
  EXPECT_EQ(child->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BORDERCOLOR),
            Color(0xff224466));
}

TEST(StyleManagerTest, NullRootItemIsHandledSafely) {
  EXPECT_TRUE(StyleManager::GetElementsBySelector(nullptr, "*").empty());
  StyleManager::ApplyStylesFromDeclarations(nullptr, "border: 2px;");

  StyleManager sm;
  ASSERT_TRUE(sm.ParseStyleData("* { border: 2px; }"));
  sm.ApplyStyles(nullptr);
}

TEST(StyleManagerTest,
     GetElementsBySelectorDeduplicatesNestedMatchesAndHandlesWhitespace) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto outer1_ptr = std::make_unique<TestBasePanel>();
  outer1_ptr->AddClass("outer");
  outer1_ptr->Initialize(app.GetRoot(), Rect(0, 0, 300, 300));
  TestBasePanel* outer1 = outer1_ptr.get();
  app.GetRoot()->AddChild(std::move(outer1_ptr));

  auto outer2_ptr = std::make_unique<TestBasePanel>();
  outer2_ptr->AddClass("outer");
  outer2_ptr->Initialize(outer1, Rect(0, 0, 200, 200));
  TestBasePanel* outer2 = outer2_ptr.get();
  outer1->AddChild(std::move(outer2_ptr));

  auto outer3_ptr = std::make_unique<TestBasePanel>();
  outer3_ptr->AddClass("outer");
  outer3_ptr->Initialize(outer2, Rect(0, 0, 100, 100));
  TestBasePanel* outer3 = outer3_ptr.get();
  outer2->AddChild(std::move(outer3_ptr));

  auto inner_ptr = std::make_unique<TestDerivedPanel>();
  inner_ptr->AddClass("inner");
  inner_ptr->Initialize(outer3, Rect(0, 0, 50, 50));
  TestDerivedPanel* inner = inner_ptr.get();
  outer3->AddChild(std::move(inner_ptr));

  // Nested .outer ancestors must not produce duplicate matches for .inner.
  const auto inner_matches =
      StyleManager::GetElementsBySelector(app.GetRoot(), ".outer .inner");
  ASSERT_EQ(inner_matches.size(), 1u);
  EXPECT_EQ(inner_matches[0], inner);

  const auto nested_outer =
      StyleManager::GetElementsBySelector(app.GetRoot(), ".outer .outer");
  ASSERT_EQ(nested_outer.size(), 2u);
  EXPECT_EQ(nested_outer[0], outer2);
  EXPECT_EQ(nested_outer[1], outer3);

  const auto deep_matches = StyleManager::GetElementsBySelector(
      app.GetRoot(), ".outer\t.outer\n.inner");
  ASSERT_EQ(deep_matches.size(), 1u);
  EXPECT_EQ(deep_matches[0], inner);

  // Empty and whitespace-only selectors must return no elements.
  EXPECT_TRUE(StyleManager::GetElementsBySelector(app.GetRoot(), "").empty());
  EXPECT_TRUE(
      StyleManager::GetElementsBySelector(app.GetRoot(), "   \t\n  ").empty());
}

TEST(StyleManagerTest,
     MalformedSelectorsAndAncestorPseudosAndColonValuesHandledSafely) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto parent_ptr = std::make_unique<TestBasePanel>();
  parent_ptr->AddClass("outer");
  parent_ptr->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestBasePanel* parent = parent_ptr.get();
  app.GetRoot()->AddChild(std::move(parent_ptr));

  auto child_ptr = std::make_unique<TestDerivedPanel>();
  child_ptr->AddClass("inner");
  child_ptr->Initialize(parent, Rect(0, 0, 100, 100));
  TestDerivedPanel* child = child_ptr.get();
  parent->AddChild(std::move(child_ptr));

  // "#" must not match untitled widgets, "." must not match, "*foo" must not
  // act as wildcard.
  EXPECT_FALSE(parent->IsFitForSelector("#"));
  EXPECT_FALSE(parent->IsFitForSelector("."));
  EXPECT_FALSE(parent->IsFitForSelector("*foo"));
  EXPECT_TRUE(parent->IsFitForSelector("*"));

  const Color initial_parent_border =
      parent->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                              WB_ITEM_BORDERCOLOR);

  // Ancestor pseudo-classes must not mis-target the ancestor widget;
  // descendant pseudo-classes on the final selector must still work.
  StyleManager sm;
  ASSERT_TRUE(sm.ParseStyleData(
      ".outer:hover .inner { border-color: #ff0000; } "
      ".outer .inner:hover { border-color: #00ff00; }"));
  sm.ApplyStyles(app.GetRoot());

  EXPECT_EQ(parent->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                    WB_ITEM_BORDERCOLOR),
            initial_parent_border);
  EXPECT_EQ(child->GetDisplayDescriptor().GetColor(WB_STATE_HOVER,
                                                   WB_ITEM_BORDERCOLOR),
            Color(0xff00ff00));

  // Property values containing ':' must be preserved by ParseDeclarations.
  class RecordingWidget : public TestBasePanel {
   public:
    bool ApplyStyle(std::string_view prop, std::string_view value,
                    const std::vector<std::string>& pseudo) override {
      if (prop == "custom-prop") {
        last_value_ = std::string(value);
        return true;
      }
      return TestBasePanel::ApplyStyle(prop, value, pseudo);
    }
    std::string last_value_;
  };
  RecordingWidget rec;
  rec.Initialize(app.GetRoot(), Rect(0, 0, 50, 50));
  StyleManager::ApplyStylesFromDeclarations(&rec, "custom-prop: a:b:c;");
  EXPECT_EQ(rec.last_value_, "a:b:c");
}

TEST(StyleManagerTest, ReapplyStylesResetsRemovedClassAndUpdatesOwnLayout) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  ASSERT_TRUE(app.LoadCSS(R"(
    basepanel { border: 1px; background-color: #111111; }
    .highlighted { border: 5px; background-color: #ff0000; width: 300px; height: 120px; }
  )"));

  auto panel_ptr = std::make_unique<TestBasePanel>();
  panel_ptr->Initialize(app.GetRoot(), Rect(10, 20, 110, 70));
  TestBasePanel* panel = panel_ptr.get();
  app.GetRoot()->AddChild(std::move(panel_ptr));

  panel->AddClass("highlighted");
  panel->ReapplyStyles();
  EXPECT_EQ(panel->GetBorderSizes(), Rect(5, 5, 5, 5));
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(0xffff0000));
  EXPECT_EQ(panel->GetPosition().Width(), 300);
  EXPECT_EQ(panel->GetPosition().Height(), 120);

  // Removing the class and calling ReapplyStyles must revert stale styles.
  panel->RemoveClass("highlighted");
  panel->ReapplyStyles();
  EXPECT_EQ(panel->GetBorderSizes(), Rect(1, 1, 1, 1));
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(0xff111111));
}

TEST(StyleManagerTest,
     PseudoClassesDoNotMutateNonStatefulPropertiesAndUnknownPseudosAreIgnored) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  ASSERT_TRUE(app.LoadCSS(R"(
    basepanel { border: 2px; background-color: #222222; visibility: visible; }
    basepanel:hover { border: 9px; visibility: hidden; overflow: scroll; scrollbar-size: 25px; }
    basepanel:unknown { background-color: #ff00ff; border: 7px; }
  )"));

  auto panel_ptr = std::make_unique<TestBasePanel>();
  panel_ptr->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestBasePanel* panel = panel_ptr.get();
  app.GetRoot()->AddChild(std::move(panel_ptr));

  panel->ReapplyStyles();

  EXPECT_EQ(panel->GetBorderSizes(), Rect(2, 2, 2, 2));
  EXPECT_FALSE(panel->IsHidden());
  EXPECT_FALSE(panel->IsHScrollbarEnabled());
  EXPECT_FALSE(panel->IsVScrollbarEnabled());
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(0xff222222));
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_HOVER,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(0xff222222));
}

TEST(StyleManagerTest,
     IndexedMatchingPreservesDeclarationOrderResetAndSubtreeScope) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto outer_ptr = std::make_unique<TestBasePanel>();
  outer_ptr->AddClass("outer");
  outer_ptr->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestBasePanel* outer = outer_ptr.get();
  app.GetRoot()->AddChild(std::move(outer_ptr));

  auto inner_ptr = std::make_unique<TestDerivedPanel>();
  inner_ptr->SetID("target");
  inner_ptr->AddClass("inner");
  inner_ptr->Initialize(outer, Rect(0, 0, 100, 100));
  TestDerivedPanel* inner = inner_ptr.get();
  outer->AddChild(std::move(inner_ptr));

  StyleManager sm;
  ASSERT_TRUE(sm.ParseStyleData(R"(
    * { border: 1px; }
    #target { border: 2px; background-color: #111111; }
    .outer .inner { border: 3px; background-color: #222222; }
    basepanel { border: 4px; }
  )"));

  // Full tree: all 4 buckets match inner; declaration order leaves border=4
  // (from inherited tag rule) and background=#222222 (from descendant rule).
  sm.ApplyStyles(app.GetRoot());
  EXPECT_EQ(inner->GetBorderSizes(), Rect(4, 4, 4, 4));
  EXPECT_EQ(inner->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(0xff222222));

  // Subtree-scoped ApplyStyles(inner): .outer is above inner, so .outer .inner
  // must NOT match; #target sets background=#111111 and basepanel sets border=4.
  sm.ApplyStyles(inner);
  EXPECT_EQ(inner->GetBorderSizes(), Rect(4, 4, 4, 4));
  EXPECT_EQ(inner->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(0xff111111));

  // Reset must clear all indices so old rules no longer apply.
  sm.Reset();
  ASSERT_TRUE(sm.ParseStyleData("#target { border: 7px; }"));
  sm.ApplyStyles(app.GetRoot());
  EXPECT_EQ(inner->GetBorderSizes(), Rect(7, 7, 7, 7));
}

TEST(StyleManagerTest, StrictHexRgbaOpacityAndPxParsingRejectOverflowAndJunk) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto panel_ptr = std::make_unique<TestBasePanel>();
  panel_ptr->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestBasePanel* panel = panel_ptr.get();
  app.GetRoot()->AddChild(std::move(panel_ptr));

  // Hex colors: 3-digit, 6-digit, and 8-digit (preserving alpha).
  StyleManager::ApplyStylesFromDeclarations(panel, "background-color: #f0a;");
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(0xffff00aa));

  StyleManager::ApplyStylesFromDeclarations(panel,
                                            "background-color: #80112233;");
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(0x80112233));

  // Malformed or overflowing hex values must be rejected.
  StyleManager::ApplyStylesFromDeclarations(
      panel,
      "background-color: #ff0000xyz;"
      "background-color: #-1;"
      "background-color: #0x123456;"
      "background-color: #123456789abcdef0;"
      "background-color: #12;");
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(0x80112233));

  // rgba(): valid 3-arg and 4-arg, reject missing ')', trailing junk,
  // overflow, and non-finite alpha.
  StyleManager::ApplyStylesFromDeclarations(
      panel, "background-color: rgba(10, 20, 30);");
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(10, 20, 30, 255));

  StyleManager::ApplyStylesFromDeclarations(
      panel, "background-color: rgba(10, 20, 30, 0.5);");
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(10, 20, 30, 127));

  StyleManager::ApplyStylesFromDeclarations(
      panel,
      "background-color: rgba(255, 0, 0, 1.0;"
      "background-color: rgba(255, 0, 0, 1.0)extra;"
      "background-color: rgba(255foo, 0, 0, 1.0);"
      "background-color: rgba(255, 0, 0, nan);"
      "background-color: rgba(255, 0, 0, inf);"
      "background-color: rgba(99999999999, 0, 0, 1.0);");
  EXPECT_EQ(panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL,
                                                   WB_ITEM_BACKGROUNDCOLOR),
            Color(10, 20, 30, 127));

  // border / ScanPXValue: negative values and overflow must be rejected.
  StyleManager::ApplyStylesFromDeclarations(panel, "border: 12px;");
  EXPECT_EQ(panel->GetBorderSizes(), Rect(12, 12, 12, 12));
  StyleManager::ApplyStylesFromDeclarations(
      panel, "border: -5px; border: 99999999999px; border: 4 px;");
  EXPECT_EQ(panel->GetBorderSizes(), Rect(12, 12, 12, 12));

  // Opacity: valid value applies; trailing junk and non-finite values rejected.
  StyleManager::ApplyStylesFromDeclarations(panel, "opacity: 0.5;");
  const Color expected_opacity =
      panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL, WB_ITEM_OPACITY);
  EXPECT_EQ(expected_opacity.A(), 127);

  StyleManager::ApplyStylesFromDeclarations(
      panel, "opacity: 0.2abc; opacity: 1px; opacity: inf; opacity: -inf;");
  EXPECT_EQ(
      panel->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL, WB_ITEM_OPACITY),
      expected_opacity);
}

TEST(StyleManagerTest, LayoutBuilderParsesValidCoordsAndRejectsOverflow) {
  TestStyleApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  ASSERT_TRUE(app.LoadXMLLayout(R"(
    <guidescriptor>
      <gui id="test_layout">
        <label id="rect_pos" pos="10,20,110,80" />
        <label id="pt_size" pos="15, 25" size="80, 40" />
        <label id="overflow_pos" pos="99999999999,0,10,10" size="50abc,20" />
      </gui>
    </guidescriptor>
  )"));

  ASSERT_TRUE(app.GenerateGUI(app.GetRoot(), "test_layout"));

  Widget* rect_pos = app.GetRoot()->FindChildByID("rect_pos");
  ASSERT_NE(rect_pos, nullptr);
  EXPECT_EQ(rect_pos->GetPosition(), Rect(10, 20, 110, 80));

  Widget* pt_size = app.GetRoot()->FindChildByID("pt_size");
  ASSERT_NE(pt_size, nullptr);
  EXPECT_EQ(pt_size->GetPosition(), Rect(15, 25, 95, 65));

  Widget* overflow_pos = app.GetRoot()->FindChildByID("overflow_pos");
  ASSERT_NE(overflow_pos, nullptr);
  // Overflow/malformed attributes are ignored, keeping the default stacked rect.
  EXPECT_EQ(overflow_pos->GetPosition().Width(), 20);
  EXPECT_EQ(overflow_pos->GetPosition().Height(), 20);
}

}  // namespace
}  // namespace gui
