#include <gtest/gtest.h>
#include <windows.h>

#include <memory>
#include <utility>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Point;
using math::Rect;

class TestBoxApplication : public Application {
 public:
  void InitHeadlessRoot(const Rect& bounds = Rect(0, 0, 800, 600)) {
    SetRoot(Root::Create(bounds));
  }

  void SetCtrlStateForTest(bool ctrl) {
    InjectMessage(ctrl ? WM_KEYDOWN : WM_KEYUP, VK_CONTROL, 0);
  }
};

class TestBoxChild : public Widget {
 public:
  int move_count() const { return move_count_; }
  int resize_count() const { return resize_count_; }
  void ResetCounts() {
    move_count_ = 0;
    resize_count_ = 0;
  }

 protected:
  void OnMove(const math::Point& /*p*/) override { ++move_count_; }
  void OnResize(const math::Size& /*s*/) override { ++resize_count_; }

 private:
  int move_count_ = 0;
  int resize_count_ = 0;
};

TEST(BoxTest, RearrangeHandlesEmptyFixedOnlyAndOverflowingChildren) {
  TestBoxApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  // Horizontal box: empty, then fixed-only (NumDynamicChildren == 0), then
  // overflowing fixed + dynamic child.
  Box* hbox = Box::Create(app.GetRoot(), Rect(0, 0, 100, 40));
  hbox->SetArrangement(BoxArrangement::WB_ARRANGE_HORIZONTAL);
  hbox->SetSizing(BoxAxis::WB_HORIZONTAL, BoxSizing::WB_SIZING_FILL);
  hbox->SetSpacing(10);  // Triggers RearrangeChildren on empty box.

  auto fixed_h = std::make_unique<TestBoxChild>();
  fixed_h->Initialize(hbox, Rect(0, 0, 120, 20));
  fixed_h->ApplyStyle("width", "120px", {});
  Widget* fixed_h_raw = fixed_h.get();
  static_cast<Widget*>(hbox)->AddChild(std::move(fixed_h));
  EXPECT_EQ(fixed_h_raw->GetPosition().Width(), 120);

  auto dyn_h = std::make_unique<TestBoxChild>();
  dyn_h->Initialize(hbox, Rect(0, 0, 30, 20));
  Widget* dyn_h_raw = dyn_h.get();
  static_cast<Widget*>(hbox)->AddChild(std::move(dyn_h));
  EXPECT_GE(dyn_h_raw->GetPosition().Width(), 0);

  // Vertical box: empty, fixed-only, then overflowing fixed + dynamic child.
  Box* vbox = Box::Create(app.GetRoot(), Rect(0, 50, 100, 150));
  vbox->SetArrangement(BoxArrangement::WB_ARRANGE_VERTICAL);
  vbox->SetSizing(BoxAxis::WB_VERTICAL, BoxSizing::WB_SIZING_FILL);
  vbox->SetSpacing(10);

  auto fixed_v = std::make_unique<TestBoxChild>();
  fixed_v->Initialize(vbox, Rect(0, 0, 20, 120));
  fixed_v->ApplyStyle("height", "120px", {});
  Widget* fixed_v_raw = fixed_v.get();
  static_cast<Widget*>(vbox)->AddChild(std::move(fixed_v));
  EXPECT_EQ(fixed_v_raw->GetPosition().Height(), 120);

  auto dyn_v = std::make_unique<TestBoxChild>();
  dyn_v->Initialize(vbox, Rect(0, 0, 20, 30));
  Widget* dyn_v_raw = dyn_v.get();
  static_cast<Widget*>(vbox)->AddChild(std::move(dyn_v));
  EXPECT_GE(dyn_v_raw->GetPosition().Height(), 0);
}

TEST(BoxTest, HorizontalLayoutSpacesAndAlignsChildren) {
  TestBoxApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Box* hbox = Box::Create(app.GetRoot(), Rect(0, 0, 200, 100));
  hbox->SetArrangement(BoxArrangement::WB_ARRANGE_HORIZONTAL);
  hbox->SetSpacing(10);
  hbox->SetAlignment(BoxAxis::WB_HORIZONTAL, Alignment::LEFT);
  hbox->SetAlignment(BoxAxis::WB_VERTICAL, Alignment::CENTER);

  auto c1 = std::make_unique<TestBoxChild>();
  c1->Initialize(hbox, Rect(0, 0, 40, 20));
  Widget* w1 = c1.get();
  static_cast<Widget*>(hbox)->AddChild(std::move(c1));

  auto c2 = std::make_unique<TestBoxChild>();
  c2->Initialize(hbox, Rect(0, 0, 30, 40));
  Widget* w2 = c2.get();
  static_cast<Widget*>(hbox)->AddChild(std::move(c2));

  EXPECT_EQ(w1->GetPosition(), Rect(0, 40, 40, 60));
  EXPECT_EQ(w2->GetPosition(), Rect(50, 30, 80, 70));

  // Center horizontally: total width = 40 + 10 + 30 = 80, offset = (200-80)/2 = 60.
  hbox->SetAlignment(BoxAxis::WB_HORIZONTAL, Alignment::CENTER);
  EXPECT_EQ(w1->GetPosition().x1, 60);
  EXPECT_EQ(w2->GetPosition().x1, 110);

  // Fill vertically stretches both children to full client height (100).
  hbox->SetSizing(BoxAxis::WB_VERTICAL, BoxSizing::WB_SIZING_FILL);
  EXPECT_EQ(w1->GetPosition().Height(), 100);
  EXPECT_EQ(w2->GetPosition().Height(), 100);
}

TEST(BoxTest, VerticalLayoutSpacesAndFillsDynamicChildren) {
  TestBoxApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Box* vbox = Box::Create(app.GetRoot(), Rect(0, 0, 120, 210));
  vbox->SetArrangement(BoxArrangement::WB_ARRANGE_VERTICAL);
  vbox->SetSpacing(10);
  vbox->SetSizing(BoxAxis::WB_HORIZONTAL, BoxSizing::WB_SIZING_FILL);
  vbox->SetSizing(BoxAxis::WB_VERTICAL, BoxSizing::WB_SIZING_FILL);

  auto c1 = std::make_unique<TestBoxChild>();
  c1->Initialize(vbox, Rect(0, 0, 20, 20));
  Widget* w1 = c1.get();
  static_cast<Widget*>(vbox)->AddChild(std::move(c1));

  auto c2 = std::make_unique<TestBoxChild>();
  c2->Initialize(vbox, Rect(0, 0, 20, 20));
  Widget* w2 = c2.get();
  static_cast<Widget*>(vbox)->AddChild(std::move(c2));

  // Available height = 210 - 10 spacing = 200 -> 100 each.
  EXPECT_EQ(w1->GetPosition(), Rect(0, 0, 120, 100));
  EXPECT_EQ(w2->GetPosition(), Rect(0, 110, 120, 210));
}

TEST(BoxTest, ChildSpacingAndLayoutStyleProperties) {
  TestBoxApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Box* box = Box::Create(app.GetRoot(), Rect(0, 0, 200, 50));
  EXPECT_TRUE(box->ApplyStyle("child-spacing", "12px", {}));
  EXPECT_FALSE(box->ApplyStyle("child-spacing", "", {}));
  EXPECT_FALSE(box->ApplyStyle("child-spacing", "invalid", {}));
  EXPECT_FALSE(box->ApplyStyle("child-spacing", "99999999999999999", {}));

  EXPECT_TRUE(box->ApplyStyle("child-layout", "horizontal", {}));
  EXPECT_EQ(box->GetArrangement(), BoxArrangement::WB_ARRANGE_HORIZONTAL);
  EXPECT_TRUE(box->ApplyStyle("child-layout", "vertical", {}));
  EXPECT_EQ(box->GetArrangement(), BoxArrangement::WB_ARRANGE_VERTICAL);
  EXPECT_TRUE(box->ApplyStyle("child-layout", "none", {}));
  EXPECT_EQ(box->GetArrangement(), BoxArrangement::WB_ARRANGE_NONE);
  EXPECT_FALSE(box->ApplyStyle("child-layout", "diagonal", {}));

  EXPECT_FALSE(box->IsMouseTransparent(Point(5, 5), WBM_MOUSEMOVE));
  EXPECT_TRUE(box->ApplyStyle("child-align-x", "center", {}));
  EXPECT_TRUE(box->ApplyStyle("child-align-y", "bottom", {}));
  EXPECT_TRUE(box->ApplyStyle("child-fill-x", "true", {}));
  EXPECT_TRUE(box->ApplyStyle("child-fill-y", "false", {}));
}

TEST(BoxTest, FillSizingWithCenterAndRightBottomAlignmentUsesPostFillSizes) {
  TestBoxApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  // Horizontal fill with RIGHT alignment: dynamic children expand to fill the
  // entire 210px width (100 + 10 spacing + 100), so starting offset must be 0
  // on the very first layout pass (not shifted right by stale 20px widths).
  Box* hbox = Box::Create(app.GetRoot(), Rect(0, 0, 210, 40));
  hbox->SetArrangement(BoxArrangement::WB_ARRANGE_HORIZONTAL);
  hbox->SetSpacing(10);
  hbox->SetAlignment(BoxAxis::WB_HORIZONTAL, Alignment::RIGHT);
  hbox->SetSizing(BoxAxis::WB_HORIZONTAL, BoxSizing::WB_SIZING_FILL);

  auto h1 = std::make_unique<TestBoxChild>();
  h1->Initialize(hbox, Rect(0, 0, 20, 20));
  Widget* hw1 = h1.get();
  static_cast<Widget*>(hbox)->AddChild(std::move(h1));

  auto h2 = std::make_unique<TestBoxChild>();
  h2->Initialize(hbox, Rect(0, 0, 20, 20));
  Widget* hw2 = h2.get();
  static_cast<Widget*>(hbox)->AddChild(std::move(h2));

  EXPECT_EQ(hw1->GetPosition(), Rect(0, 0, 100, 20));
  EXPECT_EQ(hw2->GetPosition(), Rect(110, 0, 210, 20));

  // Vertical fill with BOTTOM alignment: dynamic children expand to fill the
  // entire 210px height (100 + 10 spacing + 100), starting at y = 0.
  Box* vbox = Box::Create(app.GetRoot(), Rect(0, 50, 40, 260));
  vbox->SetArrangement(BoxArrangement::WB_ARRANGE_VERTICAL);
  vbox->SetSpacing(10);
  vbox->SetAlignment(BoxAxis::WB_VERTICAL, Alignment::BOTTOM);
  vbox->SetSizing(BoxAxis::WB_VERTICAL, BoxSizing::WB_SIZING_FILL);

  auto v1 = std::make_unique<TestBoxChild>();
  v1->Initialize(vbox, Rect(0, 0, 20, 20));
  Widget* vw1 = v1.get();
  static_cast<Widget*>(vbox)->AddChild(std::move(v1));

  auto v2 = std::make_unique<TestBoxChild>();
  v2->Initialize(vbox, Rect(0, 0, 20, 20));
  Widget* vw2 = v2.get();
  static_cast<Widget*>(vbox)->AddChild(std::move(v2));

  EXPECT_EQ(vw1->GetPosition(), Rect(0, 0, 20, 100));
  EXPECT_EQ(vw2->GetPosition(), Rect(0, 110, 20, 210));
}

TEST(BoxTest, RepositionChildReportsAccurateMovedAndResizedFlags) {
  TestBoxApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Box* vbox = Box::Create(app.GetRoot(), Rect(0, 0, 200, 200));
  vbox->SetArrangement(BoxArrangement::WB_ARRANGE_VERTICAL);

  auto child_owner = std::make_unique<TestBoxChild>();
  child_owner->Initialize(vbox, Rect(0, 0, 50, 30));
  TestBoxChild* child = child_owner.get();
  static_cast<Widget*>(vbox)->AddChild(std::move(child_owner));
  child->ResetCounts();

  // Resize only (same TopLeft): OnResize fires, OnMove must NOT fire.
  Message resize_only(&app, WBM_REPOSITION, child->GetGuid(),
                      Rect(0, 0, 80, 40), false, true);
  EXPECT_TRUE(static_cast<Widget*>(vbox)->MessageProc(resize_only));
  EXPECT_EQ(child->move_count(), 0);
  EXPECT_EQ(child->resize_count(), 1);

  child->ResetCounts();
  // Move only (same Size): OnMove fires, OnResize must NOT fire.
  Message move_only(&app, WBM_REPOSITION, child->GetGuid(),
                    Rect(10, 15, 90, 55), true, false);
  EXPECT_TRUE(static_cast<Widget*>(vbox)->MessageProc(move_only));
  EXPECT_GE(child->move_count(), 1);
  EXPECT_EQ(child->resize_count(), 0);
}

TEST(BoxTest, MouseWheelOnlyConsumesWhenChildrenOverflowClientHeight) {
  TestBoxApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));
  app.SetCtrlStateForTest(true);

  Box* vbox = Box::Create(app.GetRoot(), Rect(0, 0, 100, 100));
  vbox->SetArrangement(BoxArrangement::WB_ARRANGE_VERTICAL);
  vbox->EnableVScrollbar(true, false);

  auto c1 = std::make_unique<TestBoxChild>();
  c1->Initialize(vbox, Rect(0, 0, 50, 40));
  static_cast<Widget*>(vbox)->AddChild(std::move(c1));

  // Children height (40) <= client height (100): wheel must not be consumed.
  Message wheel_down(&app, WBM_MOUSEWHEEL, vbox->GetGuid(), -1);
  EXPECT_FALSE(static_cast<Widget*>(vbox)->MessageProc(wheel_down));
  EXPECT_EQ(vbox->GetVScrollbarPos(), 0);

  // Add another child so total height (200) > client height (100): wheel must
  // be consumed and scroll down.
  auto c2 = std::make_unique<TestBoxChild>();
  c2->Initialize(vbox, Rect(0, 0, 50, 160));
  static_cast<Widget*>(vbox)->AddChild(std::move(c2));

  EXPECT_TRUE(static_cast<Widget*>(vbox)->MessageProc(wheel_down));
  EXPECT_GT(vbox->GetVScrollbarPos(), 0);
}

}  // namespace
}  // namespace gui
