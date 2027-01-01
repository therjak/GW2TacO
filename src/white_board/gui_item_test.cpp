#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/base/color.h"

import math;
import whiteboard;
import xml;

namespace gui {
namespace {

using math::Point;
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
  void CallApplyOpacity(DrawAPI* api) { ApplyOpacity(api); }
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
  void SetMouseTransparentForTest(bool transparent) {
    mouse_transparent_ = transparent;
  }
  using Widget::ChangeContentOffsetX;
  using Widget::ChangeContentOffsetY;
  using Widget::GetFocusItem;
  using Widget::GetMouseCaptureItem;
  using Widget::GetMouseItem;
  using Widget::HasScrollState;
  using Widget::GetMousePos;
  using Widget::GetRoot;
  using Widget::ReleaseCapture;
  using Widget::ScrollbarDragged;
  using Widget::SetCapture;
  bool IsMouseTransparent(const Point& client_point,
                          MessageType message_type) override {
    if (mouse_transparent_) return true;
    return Widget::IsMouseTransparent(client_point, message_type);
  }

 private:
  bool mouse_transparent_ = false;
};

class TestBasePanel : public GuiType<"basepanel", Widget> {};
class TestDerivedPanel : public GuiType<"derivedpanel", TestBasePanel> {};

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

TEST(GuiItemTest, CoordinateTransformsAndHierarchyLookupWork) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto parent_owner = std::make_unique<TestGuiItem>();
  parent_owner->SetID("parent_id");
  parent_owner->Initialize(app.GetRoot(), Rect(50, 40, 350, 240));
  TestGuiItem* parent = parent_owner.get();
  app.GetRoot()->AddChild(std::move(parent_owner));

  auto child_owner = std::make_unique<TestGuiItem>();
  child_owner->SetID("child_id");
  child_owner->Initialize(parent, Rect(10, 20, 110, 120));
  TestGuiItem* child = child_owner.get();
  parent->AddChild(std::move(child_owner));

  EXPECT_EQ(parent->ClientToScreen(Point(5, 7)), Point(55, 47));
  EXPECT_EQ(parent->ScreenToClient(Point(55, 47)), Point(5, 7));
  EXPECT_EQ(child->ClientToScreen(Point(0, 0)), Point(60, 60));
  EXPECT_EQ(child->ScreenToClient(Point(65, 70)), Point(5, 10));

  EXPECT_EQ(app.GetRoot()->FindChildByID("parent_id"), parent);
  EXPECT_EQ(app.GetRoot()->FindChildByID("child_id"), child);
  EXPECT_EQ(app.GetRoot()->FindChildByID("missing"), nullptr);
  EXPECT_EQ(child->FindParentByID("parent_id"), parent);
  EXPECT_EQ(child->FindParentByID("missing"), nullptr);
}

TEST(GuiItemTest, HitTestingRespectsZOrderHiddenAndMouseTransparency) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto bottom_owner = std::make_unique<TestGuiItem>();
  bottom_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestGuiItem* bottom = bottom_owner.get();
  app.GetRoot()->AddChild(std::move(bottom_owner));

  auto top_owner = std::make_unique<TestGuiItem>();
  top_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestGuiItem* top = top_owner.get();
  app.GetRoot()->AddChild(std::move(top_owner));

  // Topmost child wins hit-testing.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 50, 50));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseItem(), top);

  // Hiding top falls through to bottom.
  top->Hide(true);
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 50, 50));
  app.DispatchPendingMessages();
  EXPECT_TRUE(top->IsHidden());
  EXPECT_EQ(app.GetMouseItem(), bottom);

  // Unhiding and enabling mouse transparency still falls through.
  top->Hide(false);
  top->SetMouseTransparentForTest(true);
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 50, 50));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseItem(), bottom);
}

TEST(GuiItemTest, ScrollbarPositionClampsWithinValidRange) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto item_owner = std::make_unique<TestGuiItem>();
  item_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestGuiItem* item = item_owner.get();
  app.GetRoot()->AddChild(std::move(item_owner));

  item->SetVScrollbarParameters(0, 500, 100);
  item->SetVScrollbarPos(250, true);
  EXPECT_EQ(item->GetVScrollbarPos(), 250);

  // Clamps to [min, max - view_size] = [0, 400].
  item->SetVScrollbarPos(-50, true);
  EXPECT_EQ(item->GetVScrollbarPos(), 0);
  item->SetVScrollbarPos(999, true);
  EXPECT_EQ(item->GetVScrollbarPos(), 400);

  item->SetHScrollbarParameters(10, 310, 100);
  item->SetHScrollbarPos(0, true);
  EXPECT_EQ(item->GetHScrollbarPos(), 10);
  item->SetHScrollbarPos(500, true);
  EXPECT_EQ(item->GetHScrollbarPos(), 210);
}

TEST(GuiItemTest, ConcurrentWidgetConstructionProducesUniqueGuids) {
  constexpr int kThreads = 4;
  constexpr int kWidgetsPerThread = 500;
  std::vector<std::vector<WBGUID>> per_thread_guids(kThreads);
  std::vector<std::thread> threads;
  threads.reserve(kThreads);

  for (int t = 0; t < kThreads; ++t) {
    threads.emplace_back([&, t] {
      auto& out = per_thread_guids[t];
      out.reserve(kWidgetsPerThread);
      for (int i = 0; i < kWidgetsPerThread; ++i) {
        TestGuiItem widget;
        out.push_back(widget.GetGuid());
      }
    });
  }

  for (auto& thread : threads) {
    thread.join();
  }

  std::unordered_set<WBGUID> unique_guids;
  unique_guids.reserve(kThreads * kWidgetsPerThread);
  for (const auto& guids : per_thread_guids) {
    for (WBGUID guid : guids) {
      EXPECT_NE(guid, 0);
      EXPECT_TRUE(unique_guids.insert(guid).second);
    }
  }
  EXPECT_EQ(unique_guids.size(),
            static_cast<size_t>(kThreads * kWidgetsPerThread));
}

TEST(GuiItemTest, VariadicFindItemByGuidsAndFindChildByIDsSupportZeroAndMultiArgs) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto panel_owner = std::make_unique<TestDerivedPanel>();
  panel_owner->SetID("panel_id");
  panel_owner->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  TestDerivedPanel* panel = panel_owner.get();
  app.GetRoot()->AddChild(std::move(panel_owner));

  const WBGUID guid = panel->GetGuid();

  // Zero variadic type arguments must compile and match any type.
  EXPECT_EQ(app.FindItemByGuids(guid), panel);
  EXPECT_EQ(app.GetRoot()->FindChildByIDs("panel_id"), panel);

  // Single and multiple type arguments match inherited types and reject misses.
  EXPECT_EQ(app.FindItemByGuids(guid, "button", "basepanel"), panel);
  EXPECT_EQ(app.FindItemByGuids(guid, "button", "label"), nullptr);
  EXPECT_EQ(app.GetRoot()->FindChildByIDs("panel_id", "button", "derivedpanel"),
            panel);
  EXPECT_EQ(app.GetRoot()->FindChildByIDs("panel_id", "button", "label"),
            nullptr);
}

TEST(GuiItemTest, DetachedWidgetWithoutApplicationAndNullAddChildAreSafe) {
  TestGuiItem detached;

  // Null child must be ignored; non-null child must have parent_ updated.
  detached.AddChild(nullptr);
  EXPECT_EQ(detached.NumChildren(), 0u);

  auto child_owner = std::make_unique<TestGuiItem>();
  TestGuiItem* child = child_owner.get();
  detached.AddChild(std::move(child_owner));
  EXPECT_EQ(detached.NumChildren(), 1u);
  EXPECT_EQ(child->GetParent(), &detached);

  // Operations on a detached widget (app_ == nullptr) must not dereference app_.
  detached.SetFocus();
  detached.ClearFocus();
  detached.Hide(true);
  detached.SetPosition(Rect(0, 0, 50, 50));
  EXPECT_EQ(detached.SetCapture(), nullptr);
  EXPECT_FALSE(detached.ReleaseCapture());
  EXPECT_EQ(detached.GetRoot(), nullptr);
  EXPECT_EQ(detached.GetFocusItem(), nullptr);
  EXPECT_EQ(detached.GetMouseItem(), nullptr);
  EXPECT_EQ(detached.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(detached.GetMousePos(), Point(0, 0));
  EXPECT_FALSE(detached.MarkedForDeletion());
  detached.ReapplyStyles();
  detached.SetHScrollbarPos(5);
  detached.SetVScrollbarPos(5);
  detached.ChangeContentOffsetX(5);
  detached.ChangeContentOffsetY(5);
  detached.ApplyStyle("background-image", "skin(bg)", {});
  EXPECT_EQ(detached.GetDisplayDescriptor().GetValue(WB_STATE_NORMAL,
                                                     WB_ITEM_BACKGROUNDIMAGE),
            -1);
  EXPECT_EQ(detached.GetFont(WB_STATE_NORMAL), nullptr);
  EXPECT_EQ(detached.GetFont(WB_STATE_HOVER), nullptr);
  detached.ApplyStyle("font", "default", {});
  EXPECT_EQ(detached.GetFont(WB_STATE_NORMAL), nullptr);
  EXPECT_EQ(detached.GetFont(WB_STATE_HOVER), nullptr);
}

TEST(GuiItemTest, ClientPaddingChangeUpdatesDescendantScreenRects) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto parent_owner = std::make_unique<TestGuiItem>();
  parent_owner->Initialize(app.GetRoot(), Rect(10, 20, 310, 220));
  TestGuiItem* parent = parent_owner.get();
  app.GetRoot()->AddChild(std::move(parent_owner));

  auto child_owner = std::make_unique<TestGuiItem>();
  child_owner->Initialize(parent, Rect(5, 7, 105, 107));
  TestGuiItem* child = child_owner.get();
  parent->AddChild(std::move(child_owner));

  auto grandchild_owner = std::make_unique<TestGuiItem>();
  grandchild_owner->Initialize(child, Rect(3, 4, 53, 54));
  TestGuiItem* grandchild = grandchild_owner.get();
  child->AddChild(std::move(grandchild_owner));

  EXPECT_EQ(parent->GetScreenRect(), Rect(10, 20, 310, 220));
  EXPECT_EQ(child->GetScreenRect(), Rect(15, 27, 115, 127));
  EXPECT_EQ(grandchild->GetScreenRect(), Rect(18, 31, 68, 81));

  // Changing parent's top/left client padding moves ClientToScreen(0, 0)
  // without changing parent's own screen_rect_; descendants must still update.
  parent->SetClientPadding(12, 18, 0, 0);

  EXPECT_EQ(parent->GetScreenRect(), Rect(10, 20, 310, 220));
  EXPECT_EQ(child->GetScreenRect(), Rect(27, 45, 127, 145));
  EXPECT_EQ(grandchild->GetScreenRect(), Rect(30, 49, 80, 99));
}

class ClientAreaObserverWidget : public TestGuiItem {
 public:
  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_CLIENTAREACHANGED &&
        message.GetTarget() == GetGuid()) {
      ++client_area_changed_count_;
    } else if (message.Get() == WBM_VSCROLL &&
               message.GetTarget() == GetGuid()) {
      ++vscroll_count_;
    }
    return TestGuiItem::MessageProc(message);
  }

  int client_area_changed_count() const { return client_area_changed_count_; }
  int vscroll_count() const { return vscroll_count_; }

 private:
  int client_area_changed_count_ = 0;
  int vscroll_count_ = 0;
};

TEST(GuiItemTest, ScrollingDoesNotEmitSpuriousClientAreaChangedMessages) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto widget_owner = std::make_unique<ClientAreaObserverWidget>();
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 100));
  ClientAreaObserverWidget* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));
  app.DispatchPendingMessages();

  EXPECT_EQ(widget->client_area_changed_count(), 0);

  // Enable dynamic vertical scrollbar and make content taller than view so the
  // scrollbar appears and shrinks the client rect once.
  widget->EnableVScrollbar(true, true);
  widget->SetVScrollbarParameters(0, 300, 100);
  app.DispatchPendingMessages();
  EXPECT_EQ(widget->client_area_changed_count(), 1);

  // Scrolling while the scrollbar stays visible must not fire
  // WBM_CLIENTAREACHANGED.
  widget->SetVScrollbarPos(10, true);
  widget->SetVScrollbarPos(25, true);
  widget->SetVScrollbarPos(50, true);
  app.DispatchPendingMessages();
  EXPECT_EQ(widget->vscroll_count(), 3);
  EXPECT_EQ(widget->client_area_changed_count(), 1);

  // Shrinking content back within view hides the scrollbar and expands the
  // client rect, emitting WBM_CLIENTAREACHANGED once.
  widget->SetVScrollbarPos(0, true);
  widget->SetVScrollbarParameters(0, 100, 100);
  app.DispatchPendingMessages();
  EXPECT_EQ(widget->client_area_changed_count(), 2);
}

TEST(GuiItemTest, OpacityMultiplierClampsOutOfRangeValuesAndApplyOpacityIsSafe) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto parent_owner = std::make_unique<TestGuiItem>();
  parent_owner->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  TestGuiItem* parent = parent_owner.get();
  app.GetRoot()->AddChild(std::move(parent_owner));

  auto child_owner = std::make_unique<TestGuiItem>();
  child_owner->Initialize(parent, Rect(0, 0, 50, 50));
  TestGuiItem* child = child_owner.get();
  parent->AddChild(std::move(child_owner));

  parent->SetTreeOpacityMultiplier(-0.5f);
  EXPECT_FLOAT_EQ(parent->GetTreeOpacityMultiplier(), 0.0f);
  EXPECT_FLOAT_EQ(child->GetTreeOpacityMultiplier(), 0.0f);

  parent->SetTreeOpacityMultiplier(2.5f);
  EXPECT_FLOAT_EQ(parent->GetTreeOpacityMultiplier(), 1.0f);
  EXPECT_FLOAT_EQ(child->GetTreeOpacityMultiplier(), 1.0f);

  parent->SetTreeOpacityMultiplier(std::numeric_limits<float>::quiet_NaN());
  EXPECT_FLOAT_EQ(parent->GetTreeOpacityMultiplier(), 0.0f);
  EXPECT_FLOAT_EQ(child->GetTreeOpacityMultiplier(), 0.0f);

  parent->SetTreeOpacityMultiplier(0.5f);
  EXPECT_FLOAT_EQ(parent->GetTreeOpacityMultiplier(), 0.5f);
  EXPECT_FLOAT_EQ(child->GetTreeOpacityMultiplier(), 0.5f);

  DrawAPI api;
  parent->CallApplyOpacity(nullptr);
  parent->CallApplyOpacity(&api);
}

TEST(GuiItemTest, DisplayStateAndPropertiesRejectOutOfRangeEnumsSafely) {
  const auto bad_state = static_cast<ItemState>(WB_STATE_COUNT);
  const auto neg_state = static_cast<ItemState>(-1);
  const auto bad_item = static_cast<ItemVisualComponent>(WB_ITEM_COUNT);
  const auto neg_item = static_cast<ItemVisualComponent>(-1);

  DisplayState state;
  state.SetValue(bad_item, 123);
  state.SetValue(neg_item, 456);
  EXPECT_FALSE(state.IsSet(bad_item));
  EXPECT_FALSE(state.IsSet(neg_item));
  EXPECT_EQ(state.GetValue(bad_item), -1);
  EXPECT_EQ(state.GetValue(neg_item), -1);
  EXPECT_EQ(state.GetSkin(bad_item), 0xffffffffu);
  EXPECT_EQ(state.GetColor(bad_item).argb(), 0u);

  DisplayProperties props;
  props.SetValue(WB_STATE_NORMAL, WB_ITEM_OPACITY, 42);
  props.SetValue(bad_state, WB_ITEM_OPACITY, 99);
  props.SetValue(neg_state, WB_ITEM_OPACITY, 88);
  props.SetValue(WB_STATE_NORMAL, bad_item, 77);

  EXPECT_EQ(props.GetValue(bad_state, WB_ITEM_OPACITY), 42);
  EXPECT_EQ(props.GetValue(neg_state, WB_ITEM_OPACITY), 42);
  EXPECT_EQ(props.GetValue(WB_STATE_NORMAL, bad_item), -1);
  EXPECT_EQ(props.GetValue(WB_STATE_NORMAL, neg_item), -1);
  EXPECT_EQ(props.GetSkin(bad_state, bad_item), 0xffffffffu);
  EXPECT_EQ(props.GetColor(bad_state, bad_item).argb(), 0xffffffffu);
}

class AutoResizeContentWidget : public Widget {
 public:
  void SetContentSizeForTest(math::Size size) { content_size_ = size; }
  math::Size GetContentSize() override { return content_size_; }
  void TriggerContentChanged() { ContentChanged(); }

 private:
  math::Size content_size_{40, 20};
};

TEST(GuiItemTest, ContentChangedPreservesFixedAxisAndAnchors) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto widget_owner = std::make_unique<AutoResizeContentWidget>();
  widget_owner->Initialize(app.GetRoot(), Rect(10, 20, 210, 70));
  AutoResizeContentWidget* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  // Fixed width (200px), auto height, right-anchored (right: 10px -> x2=790).
  widget->ApplyStyle("width", "200px", {});
  widget->ApplyStyle("height", "auto", {});
  widget->ApplyStyle("right", "10px", {});
  widget->ApplyStyle("top", "20px", {});
  widget->SetContentSizeForTest(math::Size(60, 85));
  widget->TriggerContentChanged();
  app.DispatchPendingMessages();

  EXPECT_EQ(widget->GetPosition().Width(), 200);
  EXPECT_EQ(widget->GetPosition().Height(), 85);
  EXPECT_EQ(widget->GetPosition().x2, 790);
  EXPECT_EQ(widget->GetPosition().y1, 20);
}

TEST(GuiItemTest, BorderColorOpacityAndLargeBorderSizesAreSafe) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto widget_owner = std::make_unique<TestGuiItem>();
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 300, 300));
  TestGuiItem* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  // Valid border-color and opacity, then invalid values must not clobber them.
  widget->ApplyStyle("border-color", "#112233", {});
  widget->ApplyStyle("border-color", "invalid_color", {});
  EXPECT_EQ(widget->GetDisplayDescriptor()
                .GetColor(WB_STATE_NORMAL, WB_ITEM_BORDERCOLOR)
                .argb(),
            0xff112233u);

  widget->ApplyStyle("border-color", "none", {});
  EXPECT_EQ(widget->GetDisplayDescriptor()
                .GetColor(WB_STATE_NORMAL, WB_ITEM_BORDERCOLOR)
                .argb(),
            0u);

  widget->ApplyStyle("opacity", "0.5", {});
  const uint32_t half_opacity =
      widget->GetDisplayDescriptor()
          .GetColor(WB_STATE_NORMAL, WB_ITEM_OPACITY)
          .argb();
  widget->ApplyStyle("opacity", "not_a_number", {});
  EXPECT_EQ(widget->GetDisplayDescriptor()
                .GetColor(WB_STATE_NORMAL, WB_ITEM_OPACITY)
                .argb(),
            half_opacity);

  // Border sizes > 127 must not wrap negative.
  widget->SetBorderSizes(200, 150, 180, 130);
  EXPECT_EQ(widget->GetBorderSizes(), Rect(200, 150, 180, 130));

  // Out-of-bounds GetChild returns nullptr safely.
  EXPECT_EQ(widget->GetChild(0), nullptr);
  EXPECT_EQ(widget->GetChild(999), nullptr);
}

TEST(GuiItemTest, CssUnitParsingRejectsGarbageUnitsAndNonFiniteFloats) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot();

  auto widget_owner = std::make_unique<TestGuiItem>();
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestGuiItem* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  // ScanPXValue must require exact "px" suffix.
  widget->ApplyStyle("border", "4px", {});
  EXPECT_EQ(widget->GetBorderSizes(), Rect(4, 4, 4, 4));
  widget->ApplyStyle("border", "9", {});
  widget->ApplyStyle("border", "9%", {});
  widget->ApplyStyle("border", "9pxgarbage", {});
  EXPECT_EQ(widget->GetBorderSizes(), Rect(4, 4, 4, 4));

  // PositionApplicator must accept valid px / % / combined expressions and
  // reject garbage suffixes or NaN/Inf.
  widget->ApplyStyle("width", "40px", {});
  widget->ApplyStyle("left", "50%-20px", {});
  const Rect valid_pos = widget->GetPositionDescriptor().GetPosition(
      math::Size(200, 200), math::Size(0, 0), Rect(0, 0, 50, 50));
  EXPECT_EQ(valid_pos.x1, 80);

  widget->ApplyStyle("left", "10abcpx", {});
  widget->ApplyStyle("left", "nanpx", {});
  widget->ApplyStyle("left", "inf%", {});
  widget->ApplyStyle("left", "50%-nanpx", {});
  const Rect after_invalid = widget->GetPositionDescriptor().GetPosition(
      math::Size(200, 200), math::Size(0, 0), Rect(0, 0, 50, 50));
  EXPECT_EQ(after_invalid.x1, 80);
}

TEST(GuiItemTest, NullSafeFactoriesAndWidgetHelpersDoNotCrash) {
  xml::XMLDocument doc;
  ASSERT_TRUE(doc.LoadFromString(
      R"(<root clickthrough="1" text="hello" title="win" singleline="1" />)"));
  const xml::XMLNode node = doc.GetDocumentNode();
  const Rect bounds(0, 0, 100, 40);

  EXPECT_EQ(Box::Factory(nullptr, node, bounds), nullptr);
  EXPECT_EQ(Button::Factory(nullptr, node, bounds), nullptr);
  EXPECT_EQ(Label::Factory(nullptr, node, bounds), nullptr);
  EXPECT_EQ(Window::Factory(nullptr, node, bounds), nullptr);
  EXPECT_EQ(TextBox::Factory(nullptr, node, bounds), nullptr);

  CssPropertyBatch batch;
  EXPECT_FALSE(batch.ApplyStyle(nullptr, "width", "10px", {}));

  TestGuiItemApplication app;
  app.InitHeadlessRoot();

  class NullHelperWidget : public Widget {
   public:
    void CallDrawBackgroundWithNullApi() {
      DrawBackgroundItem(nullptr, GetDisplayDescriptor(), GetWindowRect(),
                         WB_STATE_NORMAL, WB_ITEM_BACKGROUNDIMAGE);
    }
    bool CallHScrollbarRectsWithNull() {
      Rect r;
      return GetHScrollbarRectangles(nullptr, &r, &r, &r, &r) ||
             GetHScrollbarRectangles(&r, nullptr, &r, &r, &r) ||
             GetHScrollbarRectangles(&r, &r, nullptr, &r, &r) ||
             GetHScrollbarRectangles(&r, &r, &r, nullptr, &r) ||
             GetHScrollbarRectangles(&r, &r, &r, &r, nullptr);
    }
    bool CallVScrollbarRectsWithNull() {
      Rect r;
      return GetVScrollbarRectangles(nullptr, &r, &r, &r, &r) ||
             GetVScrollbarRectangles(&r, nullptr, &r, &r, &r) ||
             GetVScrollbarRectangles(&r, &r, nullptr, &r, &r) ||
             GetVScrollbarRectangles(&r, &r, &r, nullptr, &r) ||
             GetVScrollbarRectangles(&r, &r, &r, &r, nullptr);
    }
  };

  auto widget_owner = std::make_unique<NullHelperWidget>();
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  NullHelperWidget* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  widget->EnableHScrollbar(true, true);
  widget->EnableVScrollbar(true, true);
  widget->ApplyStyle("background-color", "#ff0000", {});

  widget->CallDrawBackgroundWithNullApi();
  EXPECT_FALSE(widget->CallHScrollbarRectsWithNull());
  EXPECT_FALSE(widget->CallVScrollbarRectsWithNull());
}

TEST(GuiItemTest, ChildrenMutationDuringVirtualTraversalDoesNotInvalidate) {
  class MutatingChild : public Widget {
   public:
    MutatingChild(Widget* sibling_to_delete, int* visit_counter)
        : sibling_to_delete_(sibling_to_delete),
          visit_counter_(visit_counter) {}

    Widget* GetItemUnderMouse(const Point& Pos, const Rect& CropRect,
                              MessageType message_type) override {
      ++(*visit_counter_);
      MutateParent();
      return Widget::GetItemUnderMouse(Pos, CropRect, message_type);
    }

    void CalculateWindowPosition(const math::Size& s) override {
      ++(*visit_counter_);
      MutateParent();
      Widget::CalculateWindowPosition(s);
    }

    void SetTreeOpacityMultiplier(float OpacityMul) override {
      ++(*visit_counter_);
      MutateParent();
      Widget::SetTreeOpacityMultiplier(OpacityMul);
    }

   private:
    void MutateParent() {
      if (mutated_ || !GetParent()) return;
      mutated_ = true;
      Widget* parent = GetParent();
      // Add enough siblings to force children_ vector reallocation.
      for (int i = 0; i < 16; ++i) {
        auto extra = std::make_unique<TestGuiItem>();
        extra->Initialize(parent, Rect(0, 0, 10, 10));
        parent->AddChild(std::move(extra));
      }
      // Mark the second sibling for deletion so traversal skips it.
      if (sibling_to_delete_) {
        sibling_to_delete_->MarkForDeletion();
      }
      SetTopmost();
    }

    Widget* sibling_to_delete_ = nullptr;
    int* visit_counter_ = nullptr;
    bool mutated_ = false;
  };

  class CountingChild : public Widget {
   public:
    explicit CountingChild(int* counter) : counter_(counter) {}

    Widget* GetItemUnderMouse(const Point& Pos, const Rect& CropRect,
                              MessageType message_type) override {
      ++(*counter_);
      return Widget::GetItemUnderMouse(Pos, CropRect, message_type);
    }

    void CalculateWindowPosition(const math::Size& s) override {
      ++(*counter_);
      Widget::CalculateWindowPosition(s);
    }

    void SetTreeOpacityMultiplier(float OpacityMul) override {
      ++(*counter_);
      Widget::SetTreeOpacityMultiplier(OpacityMul);
    }

   private:
    int* counter_ = nullptr;
  };

  // 1. Mutation during GetItemUnderMouse (reverse child traversal).
  {
    TestGuiItemApplication app;
    app.InitHeadlessRoot(Rect(0, 0, 400, 400));

    int deleted_visits = 0;
    int surviving_visits = 0;
    int mutator_visits = 0;

    auto surviving_owner = std::make_unique<CountingChild>(&surviving_visits);
    surviving_owner->Initialize(app.GetRoot(), Rect(0, 0, 50, 50));

    auto deleted_owner = std::make_unique<CountingChild>(&deleted_visits);
    deleted_owner->Initialize(app.GetRoot(), Rect(0, 0, 50, 50));
    Widget* deleted_child = deleted_owner.get();

    // Placed last so reverse traversal visits mutator first.
    auto mutator_owner =
        std::make_unique<MutatingChild>(deleted_child, &mutator_visits);
    mutator_owner->Initialize(app.GetRoot(), Rect(100, 100, 150, 150));

    app.GetRoot()->AddChild(std::move(surviving_owner));
    app.GetRoot()->AddChild(std::move(deleted_owner));
    app.GetRoot()->AddChild(std::move(mutator_owner));

    app.Send(Message(&app, WBM_MOUSEMOVE, 0, 25, 25));
    app.DispatchPendingMessages();

    EXPECT_GE(mutator_visits, 1);
    EXPECT_EQ(deleted_visits, 0);
    EXPECT_GE(surviving_visits, 1);
  }

  // 2. Mutation during WBM_REPOSITION (CalculateWindowPosition).
  {
    TestGuiItemApplication app;
    app.InitHeadlessRoot(Rect(0, 0, 400, 400));

    int deleted_visits = 0;
    int surviving_visits = 0;
    int mutator_visits = 0;

    auto deleted_owner = std::make_unique<CountingChild>(&deleted_visits);
    deleted_owner->Initialize(app.GetRoot(), Rect(0, 0, 50, 50));
    Widget* deleted_child = deleted_owner.get();

    auto mutator_owner =
        std::make_unique<MutatingChild>(deleted_child, &mutator_visits);
    mutator_owner->Initialize(app.GetRoot(), Rect(0, 0, 50, 50));

    auto surviving_owner = std::make_unique<CountingChild>(&surviving_visits);
    surviving_owner->Initialize(app.GetRoot(), Rect(0, 0, 50, 50));

    app.GetRoot()->AddChild(std::move(mutator_owner));
    app.GetRoot()->AddChild(std::move(deleted_owner));
    app.GetRoot()->AddChild(std::move(surviving_owner));

    app.Send(Message(&app, WBM_REPOSITION, app.GetRoot()->GetGuid(),
                     Rect(0, 0, 500, 500), false, true));
    app.DispatchPendingMessages();

    EXPECT_EQ(mutator_visits, 1);
    EXPECT_EQ(deleted_visits, 0);
    EXPECT_EQ(surviving_visits, 1);
  }

  // 3. Mutation during SetTreeOpacityMultiplier.
  {
    TestGuiItemApplication app;
    app.InitHeadlessRoot(Rect(0, 0, 400, 400));

    int deleted_visits = 0;
    int surviving_visits = 0;
    int mutator_visits = 0;

    auto deleted_owner = std::make_unique<CountingChild>(&deleted_visits);
    deleted_owner->Initialize(app.GetRoot(), Rect(0, 0, 50, 50));
    Widget* deleted_child = deleted_owner.get();

    auto mutator_owner =
        std::make_unique<MutatingChild>(deleted_child, &mutator_visits);
    mutator_owner->Initialize(app.GetRoot(), Rect(0, 0, 50, 50));

    auto surviving_owner = std::make_unique<CountingChild>(&surviving_visits);
    surviving_owner->Initialize(app.GetRoot(), Rect(0, 0, 50, 50));

    app.GetRoot()->AddChild(std::move(mutator_owner));
    app.GetRoot()->AddChild(std::move(deleted_owner));
    app.GetRoot()->AddChild(std::move(surviving_owner));

    app.GetRoot()->SetTreeOpacityMultiplier(0.5f);

    EXPECT_EQ(mutator_visits, 1);
    EXPECT_EQ(deleted_visits, 0);
    EXPECT_EQ(surviving_visits, 1);
  }
}

TEST(GuiItemTest, ExternalCaptureLossClearsScrollbarDragState) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 400, 400));

  auto widget_owner = std::make_unique<TestGuiItem>();
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestGuiItem* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  widget->EnableHScrollbar(true, false);
  widget->EnableVScrollbar(true, false);
  widget->SetHScrollbarParameters(0, 1000, 180);
  widget->SetVScrollbarParameters(0, 1000, 180);

  // Click on the horizontal scrollbar thumb (bottom strip of the 200x200 widget).
  const Point h_thumb_pt(30, 195);
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, h_thumb_pt.x, h_thumb_pt.y));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, h_thumb_pt.x, h_thumb_pt.y));
  app.DispatchPendingMessages();
  ASSERT_EQ(app.GetMouseCaptureItem(), widget);
  ASSERT_TRUE(widget->ScrollbarDragged());

  // Losing capture externally must clear scrollbar drag state.
  app.ReleaseCapture();
  EXPECT_FALSE(widget->ScrollbarDragged());

  // Now dragging the vertical scrollbar thumb must NOT also drag the
  // horizontal scrollbar.
  const int32_t h_pos_before = widget->GetHScrollbarPos();
  const Point v_thumb_pt(195, 30);
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, v_thumb_pt.x, v_thumb_pt.y));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, v_thumb_pt.x, v_thumb_pt.y));
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, v_thumb_pt.x + 50, v_thumb_pt.y + 40));
  app.DispatchPendingMessages();
  EXPECT_EQ(widget->GetHScrollbarPos(), h_pos_before);
  EXPECT_GT(widget->GetVScrollbarPos(), 0);
}

TEST(GuiItemTest, ScrollbarSizeAndBorderUpdatesKeepClientRectConsistent) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 400, 400));

  auto widget_owner = std::make_unique<TestGuiItem>();
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestGuiItem* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  const Rect initial_client = widget->GetClientRect();
  EXPECT_EQ(initial_client, Rect(0, 0, 200, 200));

  // Negative scrollbar-size must be rejected.
  widget->ApplyStyle("scrollbar-size", "-20px", {});
  widget->EnableVScrollbar(true, false);
  EXPECT_LT(widget->GetClientRect().x2, 200);

  // Changing scrollbar-size while visible must immediately update client_rect_,
  // and disabling the scrollbar afterwards must restore the exact original
  // client_rect_ without drift.
  widget->ApplyStyle("scrollbar-size", "24px", {});
  EXPECT_EQ(widget->GetClientRect(), Rect(0, 0, 176, 200));

  widget->EnableVScrollbar(false, false);
  EXPECT_EQ(widget->GetClientRect(), initial_client);

  // SetBorderSizes and CSS border must immediately update client_rect_
  // (returned in client space with origin (0, 0)).
  widget->SetBorderSizes(4, 6, 8, 10);
  EXPECT_EQ(widget->GetClientRect(), Rect(0, 0, 188, 184));

  widget->ApplyStyle("border", "2px", {});
  EXPECT_EQ(widget->GetClientRect(), Rect(0, 0, 196, 196));
}

TEST(GuiItemTest, ScrollbarStyleMetricsDoNotEagerlyAllocateScrollState) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 400, 300));

  auto widget_owner = std::make_unique<TestGuiItem>();
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
  TestGuiItem* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  EXPECT_FALSE(widget->HasScrollState());

  // Non-default scrollbar CSS metrics (e.g. from UI.css '*') must not allocate
  // ScrollState until scrollbars are actually used.
  EXPECT_TRUE(widget->ApplyStyle("scrollbar-size", "11px", {}));
  EXPECT_TRUE(widget->ApplyStyle("scrollbar-button-size", "11px", {}));
  EXPECT_TRUE(widget->ApplyStyle("scrollbar-thumb-minimum-size", "16px", {}));
  EXPECT_FALSE(widget->HasScrollState());

  // Once a scrollbar is enabled, the previously styled metrics take effect.
  widget->EnableVScrollbar(true, false);
  EXPECT_TRUE(widget->HasScrollState());
  EXPECT_EQ(widget->GetClientRect(), Rect(0, 0, 189, 200));
}

TEST(GuiItemTest, CollectInputRectsRespectsCapturesInputRegion) {
  class NonCapturingWidget : public Widget {
   public:
    using Widget::CollectInputRects;

   protected:
    [[nodiscard]] bool CapturesInputRegion() const override { return false; }
  };

  class CapturingWidget : public Widget {
   public:
    using Widget::CollectInputRects;
  };

  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 400, 400));

  auto container_owner = std::make_unique<NonCapturingWidget>();
  container_owner->Initialize(app.GetRoot(), Rect(10, 20, 210, 220));
  NonCapturingWidget* container = container_owner.get();
  app.GetRoot()->AddChild(std::move(container_owner));

  // Non-capturing widget with no children produces no input rects.
  std::vector<Rect> rects;
  container->CollectInputRects(Rect(0, 0, 400, 400), rects, true);
  EXPECT_TRUE(rects.empty());

  // A capturing child inside a non-capturing parent still contributes its rect.
  auto child_owner = std::make_unique<CapturingWidget>();
  child_owner->Initialize(container, Rect(5, 10, 55, 60));
  container->AddChild(std::move(child_owner));

  rects.clear();
  container->CollectInputRects(Rect(0, 0, 400, 400), rects, true);
  ASSERT_EQ(rects.size(), 1u);
  EXPECT_EQ(rects[0], Rect(15, 30, 65, 80));
}

TEST(GuiItemTest, RenderWidgetTreeOrdersDrawsAndRestoresDrawState) {
  std::vector<std::string> events;

  class RecordingWidget : public Widget {
   public:
    RecordingWidget(std::string name, std::vector<std::string>* log,
                    bool mutate_state = false)
        : name_(std::move(name)), log_(log), mutate_state_(mutate_state) {}

   protected:
    void OnDraw(DrawAPI* api) override {
      log_->push_back(name_ + ":draw");
      if (mutate_state_) {
        api->SetOpacity(42);
        api->SetOffset(Point(999, 999));
      }
    }
    void OnPostDraw(DrawAPI* api) override {
      log_->push_back(name_ + ":post:" + std::to_string(api->GetOpacity()));
    }

   private:
    std::string name_;
    std::vector<std::string>* log_;
    bool mutate_state_;
  };

  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 400, 300));

  auto parent_owner = std::make_unique<RecordingWidget>("parent", &events);
  parent_owner->Initialize(app.GetRoot(), Rect(10, 20, 210, 170));
  Widget* parent = parent_owner.get();
  app.GetRoot()->AddChild(std::move(parent_owner));

  auto child_owner =
      std::make_unique<RecordingWidget>("child", &events, /*mutate_state=*/true);
  child_owner->Initialize(parent, Rect(5, 5, 55, 55));
  parent->AddChild(std::move(child_owner));

  auto hidden_owner = std::make_unique<RecordingWidget>("hidden", &events);
  hidden_owner->Initialize(parent, Rect(0, 0, 20, 20));
  hidden_owner->Hide(true);
  parent->AddChild(std::move(hidden_owner));
  app.DispatchPendingMessages();

  DrawAPI api;
  api.SetParentCropRect(Rect(1, 2, 300, 200));
  api.SetCropRect(Rect(3, 4, 100, 100));
  api.SetOffset(Point(7, 8));
  api.SetOpacity(200);

  RenderWidgetTree(app.GetRoot(), &api);

  // Order: parent draw -> child draw -> child post (with mutated opacity 42)
  // -> parent post (with parent's restored opacity 255, not child's 42).
  // Hidden child is skipped.
  ASSERT_EQ(events.size(), 4u);
  EXPECT_EQ(events[0], "parent:draw");
  EXPECT_EQ(events[1], "child:draw");
  EXPECT_EQ(events[2], "child:post:42");
  EXPECT_EQ(events[3], "parent:post:255");

  // Outer DrawAPI state is restored by ScopedDrawState.
  EXPECT_EQ(api.GetParentCropRect(), Rect(1, 2, 300, 200));
  EXPECT_EQ(api.GetCropRect(), Rect(3, 4, 100, 100));
  EXPECT_EQ(api.GetOffset(), Point(7, 8));
  EXPECT_EQ(api.GetOpacity(), 200u);
}

TEST(GuiItemTest, LayoutWidgetTreeReconcilesDirtySubtreeAndClearsFlags) {
  TestGuiItemApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto parent_owner = std::make_unique<TestGuiItem>();
  parent_owner->Initialize(app.GetRoot(), Rect(10, 20, 310, 220));
  TestGuiItem* parent = parent_owner.get();
  app.GetRoot()->AddChild(std::move(parent_owner));

  auto child_owner = std::make_unique<TestGuiItem>();
  child_owner->Initialize(parent, Rect(5, 7, 105, 107));
  TestGuiItem* child = child_owner.get();
  parent->AddChild(std::move(child_owner));

  // Adding children marks the subtree dirty up to root.
  EXPECT_TRUE(app.GetRoot()->IsLayoutDirty());
  EXPECT_TRUE(parent->IsLayoutDirty());
  EXPECT_TRUE(child->IsLayoutDirty());

  LayoutWidgetTree(app.GetRoot());

  // After layout pass, all dirty flags are cleared and screen rects are exact.
  EXPECT_FALSE(app.GetRoot()->IsLayoutDirty());
  EXPECT_FALSE(parent->IsLayoutDirty());
  EXPECT_FALSE(child->IsLayoutDirty());
  EXPECT_EQ(parent->GetScreenRect(), Rect(10, 20, 310, 220));
  EXPECT_EQ(child->GetScreenRect(), Rect(15, 27, 115, 127));

  // Marking leaf dirty propagates only up to root; LayoutWidgetTree clears it.
  child->MarkLayoutDirty();
  EXPECT_TRUE(app.GetRoot()->IsLayoutDirty());
  EXPECT_TRUE(parent->IsLayoutDirty());
  EXPECT_TRUE(child->IsLayoutDirty());

  LayoutWidgetTree(app.GetRoot());
  EXPECT_FALSE(app.GetRoot()->IsLayoutDirty());
  EXPECT_FALSE(parent->IsLayoutDirty());
  EXPECT_FALSE(child->IsLayoutDirty());
}

}  // namespace
}  // namespace gui
