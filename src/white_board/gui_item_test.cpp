#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/base/color.h"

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

  void DispatchPendingMessages() { ProcessPendingMessages(); }
};

class TestGuiItem : public Widget {
 public:
  std::vector<std::string> CallExplode(std::string_view value) {
    return ExplodeValueWithoutSplittingParameters(value);
  }

  void CallDrawBorder(DrawAPI* api) { DrawBorder(api); }
  void CallSetChildAsTopmost(int32_t index) { SetChildAsTopmost(index); }
  void CallSetChildAsBottommost(int32_t index) { SetChildAsBottommost(index); }
  void CallScrollbarDisplayHelper(const ScrollbarParams& s, int32_t* a1,
                                  int32_t* a2, int32_t* thumbsize,
                                  int32_t* thumbpos) {
    ScrollbardisplayHelperFunct(s, a1, a2, thumbsize, thumbpos);
  }
  int32_t CallCalculateScrollbarMovement(const ScrollbarParams& s,
                                         int32_t scrollbarsize, int32_t delta) {
    return CalculateScrollbarMovement(s, scrollbarsize, delta);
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

TEST(GuiItemTest, ScrollbarMathHandlesZeroRangeAndTinyTrackSafely) {
  TestGuiItem item;

  // 1. Degenerate scroll range: min == max (scrollsize == 0).
  ScrollbarParams zero_range;
  zero_range.min_scroll_ = 10;
  zero_range.max_scroll_ = 10;
  zero_range.view_size_ = 50;
  zero_range.scroll_pos_ = 10;
  zero_range.drag_start_position_ = 10;

  int32_t a1 = 0;
  int32_t a2 = 100;
  int32_t thumbsize = 0;
  int32_t thumbpos = 0;
  item.CallScrollbarDisplayHelper(zero_range, &a1, &a2, &thumbsize, &thumbpos);
  EXPECT_GE(thumbsize, 4);
  EXPECT_EQ(thumbpos, a1);
  EXPECT_EQ(item.CallCalculateScrollbarMovement(zero_range, 100, 20), 10);

  // 2. Content fits in view: scrollsize == view_size (scrollable == 0).
  ScrollbarParams fits;
  fits.min_scroll_ = 0;
  fits.max_scroll_ = 50;
  fits.view_size_ = 50;
  fits.scroll_pos_ = 0;
  fits.drag_start_position_ = 0;
  EXPECT_EQ(item.CallCalculateScrollbarMovement(fits, 100, 15), 0);

  // 3. Tiny widget where track_range < 0 (smaller than 2 * button + min thumb).
  ScrollbarParams normal;
  normal.min_scroll_ = 0;
  normal.max_scroll_ = 200;
  normal.view_size_ = 50;
  normal.scroll_pos_ = 40;
  normal.drag_start_position_ = 40;
  EXPECT_EQ(item.CallCalculateScrollbarMovement(normal, 10, 5), 40);
}

TEST(GuiItemTest, BoxRearrangeHandlesEmptyFixedOnlyAndOverflowingChildren) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  // Horizontal box: empty, then fixed-only (NumDynamicChildren == 0), then
  // overflowing fixed + dynamic child.
  Box* hbox = Box::Create(app.GetRoot(), Rect(0, 0, 100, 40));
  hbox->SetArrangement(BoxArrangement::WB_ARRANGE_HORIZONTAL);
  hbox->SetSizing(BoxAxis::WB_HORIZONTAL, BoxSizing::WB_SIZING_FILL);
  hbox->SetSpacing(10);  // Triggers RearrangeChildren on empty box.

  auto fixed_h = std::make_unique<TestGuiItem>();
  fixed_h->Initialize(hbox, Rect(0, 0, 120, 20));
  fixed_h->ApplyStyle("width", "120px", {});
  Widget* fixed_h_raw = fixed_h.get();
  static_cast<Widget*>(hbox)->AddChild(std::move(fixed_h));
  EXPECT_EQ(fixed_h_raw->GetPosition().Width(), 120);

  auto dyn_h = std::make_unique<TestGuiItem>();
  dyn_h->Initialize(hbox, Rect(0, 0, 30, 20));
  Widget* dyn_h_raw = dyn_h.get();
  static_cast<Widget*>(hbox)->AddChild(std::move(dyn_h));
  EXPECT_GE(dyn_h_raw->GetPosition().Width(), 0);

  // Vertical box: empty, fixed-only, then overflowing fixed + dynamic child.
  Box* vbox = Box::Create(app.GetRoot(), Rect(0, 50, 100, 150));
  vbox->SetArrangement(BoxArrangement::WB_ARRANGE_VERTICAL);
  vbox->SetSizing(BoxAxis::WB_VERTICAL, BoxSizing::WB_SIZING_FILL);
  vbox->SetSpacing(10);

  auto fixed_v = std::make_unique<TestGuiItem>();
  fixed_v->Initialize(vbox, Rect(0, 0, 20, 120));
  fixed_v->ApplyStyle("height", "120px", {});
  Widget* fixed_v_raw = fixed_v.get();
  static_cast<Widget*>(vbox)->AddChild(std::move(fixed_v));
  EXPECT_EQ(fixed_v_raw->GetPosition().Height(), 120);

  auto dyn_v = std::make_unique<TestGuiItem>();
  dyn_v->Initialize(vbox, Rect(0, 0, 20, 30));
  Widget* dyn_v_raw = dyn_v.get();
  static_cast<Widget*>(vbox)->AddChild(std::move(dyn_v));
  EXPECT_GE(dyn_v_raw->GetPosition().Height(), 0);
}

TEST(GuiItemTest, StyleManagerAppliesRulesInDeclarationOrder) {
  TestGuiItemApplication app;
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

class FocusEventWidget : public Widget {
 public:
  FocusEventWidget(std::string_view name, std::vector<std::string>* log)
      : name_(name), log_(log) {}

  bool MessageProc(const Message& message) override {
    if (message.GetTarget() == GetGuid()) {
      if (message.Get() == WBM_FOCUSLOST) {
        log_->push_back(name_ + ":lost");
        return true;
      }
      if (message.Get() == WBM_FOCUSGAINED) {
        log_->push_back(name_ + ":gained");
        return true;
      }
    }
    return Widget::MessageProc(message);
  }

 private:
  std::string name_;
  std::vector<std::string>* log_;
};

TEST(GuiItemTest, SetFocusClearsChildFocusOrdersEventsAndClearFocusWorks) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  std::vector<std::string> events;
  auto parent_owner = std::make_unique<FocusEventWidget>("parent", &events);
  parent_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  FocusEventWidget* parent = parent_owner.get();
  app.GetRoot()->AddChild(std::move(parent_owner));

  auto child_owner = std::make_unique<FocusEventWidget>("child", &events);
  child_owner->Initialize(parent, Rect(0, 0, 100, 100));
  FocusEventWidget* child = child_owner.get();
  parent->AddChild(std::move(child_owner));

  // Focus child first.
  child->SetFocus();
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetFocusItem(), child);
  EXPECT_TRUE(child->InFocus());
  EXPECT_TRUE(parent->InFocus());

  // Focusing parent must clear parent->child_in_focus_ and send FOCUSLOST
  // before FOCUSGAINED.
  events.clear();
  parent->SetFocus();
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetFocusItem(), parent);
  EXPECT_FALSE(child->InFocus());
  EXPECT_TRUE(parent->InFocus());
  ASSERT_EQ(events.size(), 2u);
  EXPECT_EQ(events[0], "child:lost");
  EXPECT_EQ(events[1], "parent:gained");

  // ClearFocus on parent must remove focus from parent and emit FOCUSLOST.
  events.clear();
  parent->ClearFocus();
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetFocusItem(), app.GetRoot());
  EXPECT_FALSE(parent->InFocus());
  ASSERT_EQ(events.size(), 1u);
  EXPECT_EQ(events[0], "parent:lost");
}

TEST(GuiItemTest, StyleManagerStripsUnclosedAndSlashStarSlashCommentsSafely) {
  TestGuiItemApplication app;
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

TEST(GuiItemTest, StyleManagerHandlesEmptyTrailingCommaAndColonOnlySelectors) {
  TestGuiItemApplication app;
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

TEST(GuiItemTest, SkinAddMosaicParsesHighBitArgbColorsAndIgnoresMalformed) {
  Skin skin;
  skin.AddElement("tile", 1, SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH,
                  SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH);

  // 8-digit ARGB >= 0x80000000 (e.g. ffffffff) and malformed numeric values
  // must not throw std::out_of_range / std::invalid_argument.
  Mosaic* m = skin.AddMosaic(
      "test_mosaic",
      "tile: top:1; left:2; color:ffffffff; | "
      "tile: top:bad; width:; height:999999999999; color:nothex;",
      0, 0, 0, 0);
  ASSERT_NE(m, nullptr);
  EXPECT_NE(skin.GetElementID("test_mosaic"), 0xffffffffu);
}

TEST(GuiItemTest, BoxChildSpacingHandlesValidAndMalformedValuesWithoutThrow) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Box* box = Box::Create(app.GetRoot(), Rect(0, 0, 200, 50));
  EXPECT_TRUE(box->ApplyStyle("child-spacing", "12px", {}));
  EXPECT_FALSE(box->ApplyStyle("child-spacing", "", {}));
  EXPECT_FALSE(box->ApplyStyle("child-spacing", "invalid", {}));
  EXPECT_FALSE(box->ApplyStyle("child-spacing", "99999999999999999", {}));
}

TEST(GuiItemTest, WindowClientClickDoesNotCaptureAndTitleBarClickCaptures) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Window* win = Window::Create(app.GetRoot(), Rect(100, 100, 300, 300), "Win",
                               WB_WINDOW_TITLE | WB_WINDOW_MOVEABLE |
                                   WB_WINDOW_RESIZABLE | WB_WINDOW_CLOSEABLE);

  // Click inside client area (center of window): must not capture mouse.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 200, 200));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 200, 200));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseItem(), win);
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(win->GetDragMode(), 0u);

  // Click on title bar (non-client top strip, away from close button/corners):
  // must capture mouse and enter WB_DRAGMODE_MOVE.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 200, 108));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 200, 108));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), win);
  EXPECT_EQ(win->GetDragMode(), WB_DRAGMODE_MOVE);

  // Release left button: must release capture and clear drag mode.
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 200, 108));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(win->GetDragMode(), 0u);
}

class CommandCountingContainer : public Widget {
 public:
  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_COMMAND) {
      ++command_count_;
      return true;
    }
    return Widget::MessageProc(message);
  }

  int command_count() const { return command_count_; }

 private:
  int command_count_ = 0;
};

TEST(GuiItemTest, ButtonOnlyFiresCommandWhenItOwnedMouseCapture) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto container_owner = std::make_unique<CommandCountingContainer>();
  container_owner->Initialize(app.GetRoot(), Rect(0, 0, 400, 400));
  CommandCountingContainer* container = container_owner.get();
  app.GetRoot()->AddChild(std::move(container_owner));

  Button* btn = Button::Create(container, Rect(50, 50, 150, 90), "Click");

  // 1. Mouse-up over button without prior press on button: no WBM_COMMAND.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 100, 70));
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(container->command_count(), 0);

  // 2. Press on button + release outside button: releases capture, no command.
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 100, 70));
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 300, 300));
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 300, 300));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(container->command_count(), 0);

  // 3. Press on button + release on button: fires WBM_COMMAND once.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 100, 70));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 100, 70));
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(container->command_count(), 1);
}

TEST(GuiItemTest, ApplyStyleHandlesEmptyPropertyAndHighOpacityWithoutUB) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto item_owner = std::make_unique<TestGuiItem>();
  item_owner->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  TestGuiItem* item = item_owner.get();
  app.GetRoot()->AddChild(std::move(item_owner));

  // Empty property name must not read prop[0] out of bounds.
  EXPECT_FALSE(item->ApplyStyle("", "10px", {}));

  // Opacity > 0.5 (e.g. 1.0 -> 255 * 0x01010101u) must not trigger signed
  // 32-bit overflow and must encode 0xffffffff.
  EXPECT_TRUE(item->ApplyStyle("opacity", "1.0", {}));
  EXPECT_EQ(
      item->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL, WB_ITEM_OPACITY),
      Color(0xffffffff));

  EXPECT_TRUE(item->ApplyStyle("opacity", "0.0", {}));
  EXPECT_EQ(
      item->GetDisplayDescriptor().GetColor(WB_STATE_NORMAL, WB_ITEM_OPACITY),
      Color(0x00000000));
}

TEST(GuiItemTest, WindowNullTitleCtorAndTitleElementPosPreservedAfterStyle) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  // Passing nullptr for title must not invoke UB.
  Window* win =
      Window::Create(app.GetRoot(), Rect(50, 50, 350, 250), nullptr);
  EXPECT_EQ(win->GetTitle(), "");

  const Rect expected_title_pos =
      win->GetElementPos(WindowElement::WB_WINELEMENT_TITLE);
  EXPECT_EQ(expected_title_pos.Width(), win->GetWindowRect().Width());
  EXPECT_EQ(expected_title_pos.Height(), 15);

  // Applying a non-pseudo style must not shrink WB_WINELEMENT_TITLE to 10x10.
  EXPECT_TRUE(win->ApplyStyle("border", "2px", {}));
  const Rect after_style_pos =
      win->GetElementPos(WindowElement::WB_WINELEMENT_TITLE);
  EXPECT_EQ(after_style_pos.Width(), win->GetWindowRect().Width());
  EXPECT_EQ(after_style_pos.Height(), 15);
}

TEST(GuiItemTest, DisplayPropertiesGetValueFallsBackToNormalState) {
  DisplayProperties props;

  // Unset component returns -1.
  EXPECT_EQ(props.GetValue(WB_STATE_HOVER, WB_ITEM_BACKGROUNDALIGNMENT_X), -1);

  // Value set on WB_STATE_NORMAL is inherited by hover/active/disabled states.
  props.SetValue(WB_STATE_NORMAL, WB_ITEM_BACKGROUNDALIGNMENT_X,
                 static_cast<int32_t>(Alignment::RIGHT));
  EXPECT_EQ(props.GetValue(WB_STATE_NORMAL, WB_ITEM_BACKGROUNDALIGNMENT_X),
            static_cast<int32_t>(Alignment::RIGHT));
  EXPECT_EQ(props.GetValue(WB_STATE_HOVER, WB_ITEM_BACKGROUNDALIGNMENT_X),
            static_cast<int32_t>(Alignment::RIGHT));
  EXPECT_EQ(props.GetValue(WB_STATE_ACTIVE, WB_ITEM_BACKGROUNDALIGNMENT_X),
            static_cast<int32_t>(Alignment::RIGHT));
  EXPECT_EQ(props.GetValue(WB_STATE_DISABLED, WB_ITEM_BACKGROUNDALIGNMENT_X),
            static_cast<int32_t>(Alignment::RIGHT));

  // State-specific override wins for that state without affecting others.
  props.SetValue(WB_STATE_HOVER, WB_ITEM_BACKGROUNDALIGNMENT_X,
                 static_cast<int32_t>(Alignment::CENTER));
  EXPECT_EQ(props.GetValue(WB_STATE_HOVER, WB_ITEM_BACKGROUNDALIGNMENT_X),
            static_cast<int32_t>(Alignment::CENTER));
  EXPECT_EQ(props.GetValue(WB_STATE_ACTIVE, WB_ITEM_BACKGROUNDALIGNMENT_X),
            static_cast<int32_t>(Alignment::RIGHT));
}

}  // namespace
}  // namespace gui
