#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Point;
using math::Rect;

class TestContextMenuApplication : public Application {
 public:
  void InitHeadlessRoot(const Rect& bounds = Rect(0, 0, 800, 600)) {
    SetRoot(Root::Create(bounds));
  }

  void InitHeadlessAtlas(int32_t width = 64, int32_t height = 64) {
    SetAtlas(std::make_unique<Atlas>(width, height));
  }

  void SetMousePosForTest(Point pos) { mouse_pos_ = pos; }
  void RefreshMouseItem() { Application::UpdateMouseItem(); }
  void DispatchPendingMessages() { ProcessPendingMessages(); }
  void FlushTrash() { CleanTrash(); }
};

class TestContextMenu : public ContextMenu {
 public:
  using ContextMenu::ContextMenu;

  static TestContextMenu* CreateForTest(Widget* parent, const Rect& pos,
                                        WBGUID target) {
    auto menu = std::make_unique<TestContextMenu>(target);
    menu->Initialize(parent, pos);
    TestContextMenu* raw = menu.get();
    parent->AddChild(std::move(menu));
    return raw;
  }

  void CallSpawnSubMenu(int32_t idx) { SpawnSubMenu(idx); }
  ContextMenu* SubMenu() const { return GetSubMenu(); }
  ContextMenu* ParentMenu() const { return GetParentMenu(); }
};

TEST(ContextMenuTest, DismissingSubMenuMarksEntireMenuHierarchyForDeletion) {
  TestContextMenuApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  TestContextMenu* root_menu =
      TestContextMenu::CreateForTest(app.GetRoot(), Rect(10, 10, 110, 110), 0);
  ContextItem* parent_item = root_menu->AddItem("Parent", 1);
  parent_item->AddItem("Child", 2);

  root_menu->CallSpawnSubMenu(0);
  ContextMenu* sub_menu = root_menu->SubMenu();
  ASSERT_NE(sub_menu, nullptr);
  ASSERT_EQ(sub_menu->GetParent(), app.GetRoot());

  // Move mouse outside the menu hierarchy and dispatch a click to the submenu.
  app.SetMousePosForTest(Point(700, 500));
  app.RefreshMouseItem();

  Message click_outside(&app, WBM_LEFTBUTTONDOWN, sub_menu->GetGuid(), 700,
                        500);
  EXPECT_TRUE(static_cast<Widget*>(sub_menu)->MessageProc(click_outside));

  // Both the submenu and its parent menu must be marked for deletion.
  EXPECT_TRUE(sub_menu->MarkedForDeletion());
  EXPECT_TRUE(root_menu->MarkedForDeletion());
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);

  app.FlushTrash();
}

TEST(ContextMenuTest,
     DestroyingParentMenuBeforeSubMenuClearsParentLinkAndCopyOf) {
  TestContextMenuApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  TestContextMenu* root_menu =
      TestContextMenu::CreateForTest(app.GetRoot(), Rect(10, 10, 110, 110), 0);
  ContextItem* parent_item = root_menu->AddItem("Parent", 1);
  parent_item->AddItem("Original", 42);

  root_menu->CallSpawnSubMenu(0);
  ContextMenu* sub_menu = root_menu->SubMenu();
  ASSERT_NE(sub_menu, nullptr);

  // Destroy parent menu directly while its sibling submenu is still alive.
  delete root_menu;

  // Mutating the copied item in sub_menu must not dereference freed copy_of_.
  ContextItem* copied_item = sub_menu->GetItem(42);
  ASSERT_NE(copied_item, nullptr);
  copied_item->SetText("Updated");
  copied_item->SetHighlight(true);

  // Destroying sub_menu afterwards must not dereference freed parent_menu_.
  delete sub_menu;
}

TEST(ContextMenuTest, AddItemGetItemAndSubmenuLookupWork) {
  TestContextMenuApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  TestContextMenu* menu =
      TestContextMenu::CreateForTest(app.GetRoot(), Rect(10, 10, 110, 110), 0);
  ContextItem* first = menu->AddItem("First", 10, true, false);
  menu->AddSeparator();
  ContextItem* second = menu->AddItem("Second", 20, false, true);

  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  EXPECT_EQ(menu->GetItem(0), nullptr);
  EXPECT_EQ(menu->GetItem(10), first);
  EXPECT_EQ(menu->GetItem(20), second);
  EXPECT_EQ(menu->GetItem(999), nullptr);

  ContextItem* zero_id = menu->AddItem("Zero", 0);
  EXPECT_EQ(menu->GetItem(0), zero_id);

  // Sub-items are reachable via the spawned submenu's GetItem().
  first->AddItem("Nested", 30);
  menu->CallSpawnSubMenu(0);
  ContextMenu* sub_menu = menu->SubMenu();
  ASSERT_NE(sub_menu, nullptr);
  EXPECT_NE(sub_menu->GetItem(30), nullptr);
  EXPECT_EQ(sub_menu->GetItem(999), nullptr);
}

class ContextTargetWidget : public Widget {
 public:
  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_CONTEXTMESSAGE) {
      received_ids_.push_back(message.Data());
      return true;
    }
    return Widget::MessageProc(message);
  }

  const std::vector<int32_t>& received_ids() const { return received_ids_; }

 private:
  std::vector<int32_t> received_ids_;
};

bool LoadSimpleMenuFont(FontDescription& desc) {
  constexpr int32_t kTexW = 32;
  constexpr int32_t kTexH = 32;
  std::vector<uint8_t> image(static_cast<size_t>(kTexW) * kTexH * 4, 0xFF);
  std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=20 base=15\n"
      "char id=65 x=0 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=66 x=8 y=0 width=8 height=12 xoffset=0 yoffset=0 xadvance=10\n";
  return desc.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt.data()),
                             static_cast<int32_t>(fnt.size()), image.data(),
                             kTexW, kTexH);
}

TEST(ContextMenuTest,
     DragFromParentMenuToSubMenuTriggersItemAndMiddleButtonUpDismisses) {
  TestContextMenuApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));
  app.InitHeadlessAtlas();

  FontDescription desc;
  ASSERT_TRUE(LoadSimpleMenuFont(desc));
  ASSERT_TRUE(app.InitFont("default", &desc));

  auto target_owner = std::make_unique<ContextTargetWidget>();
  target_owner->Initialize(app.GetRoot(), Rect(0, 0, 10, 10));
  ContextTargetWidget* target = target_owner.get();
  app.GetRoot()->AddChild(std::move(target_owner));

  TestContextMenu* root_menu = TestContextMenu::CreateForTest(
      app.GetRoot(), Rect(10, 10, 110, 40), target->GetGuid());
  ContextItem* parent_item = root_menu->AddItem("AA", 1);
  parent_item->AddItem("BB", 42);
  root_menu->CallSpawnSubMenu(0);
  ContextMenu* sub_menu = root_menu->SubMenu();
  ASSERT_NE(sub_menu, nullptr);
  app.DispatchPendingMessages();

  // Press on parent menu, then drag into submenu item and release.
  const Point parent_pt = root_menu->GetScreenRect().Center();
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, parent_pt.x, parent_pt.y));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, parent_pt.x, parent_pt.y));
  app.DispatchPendingMessages();

  const Point sub_pt = sub_menu->GetScreenRect().Center();
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, sub_pt.x, sub_pt.y));
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, sub_pt.x, sub_pt.y));
  app.DispatchPendingMessages();

  ASSERT_EQ(target->received_ids().size(), 1u);
  EXPECT_EQ(target->received_ids()[0], 42);
  EXPECT_TRUE(root_menu->MarkedForDeletion());
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  app.FlushTrash();

  // Middle-button press inside menu followed by middle-button release outside
  // must dismiss the menu and release capture.
  TestContextMenu* menu2 = TestContextMenu::CreateForTest(
      app.GetRoot(), Rect(10, 10, 110, 40), target->GetGuid());
  menu2->AddItem("AA", 7);
  app.DispatchPendingMessages();

  const Point inside_pt = menu2->GetScreenRect().Center();
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, inside_pt.x, inside_pt.y));
  app.Send(Message(&app, WBM_MIDDLEBUTTONDOWN, 0, inside_pt.x, inside_pt.y));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), menu2);

  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 500, 500));
  app.Send(Message(&app, WBM_MIDDLEBUTTONUP, 0, 500, 500));
  app.DispatchPendingMessages();
  EXPECT_TRUE(menu2->MarkedForDeletion());
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  app.FlushTrash();
}

TEST(ContextMenuTest, DeletedMenuDoesNotReacquireCaptureOnSubsequentClick) {
  TestContextMenuApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  TestContextMenu* menu =
      TestContextMenu::CreateForTest(app.GetRoot(), Rect(10, 10, 110, 110), 0);
  menu->AddItem("Item", 1);

  // Move mouse outside and dismiss the menu.
  app.SetMousePosForTest(Point(500, 500));
  app.RefreshMouseItem();

  Message click_outside(&app, WBM_LEFTBUTTONDOWN, menu->GetGuid(), 500, 500);
  EXPECT_TRUE(static_cast<Widget*>(menu)->MessageProc(click_outside));
  ASSERT_TRUE(menu->MarkedForDeletion());
  ASSERT_EQ(app.GetMouseCaptureItem(), nullptr);

  // A second click arriving before CleanTrash() must not re-acquire capture.
  EXPECT_TRUE(static_cast<Widget*>(menu)->MessageProc(click_outside));
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);

  app.FlushTrash();
}

TEST(ContextMenuTest, SubMenuClickChecksHierarchyFromRootNotSelf) {
  TestContextMenuApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  TestContextMenu* root_menu =
      TestContextMenu::CreateForTest(app.GetRoot(), Rect(10, 10, 110, 110), 0);
  ContextItem* parent_item = root_menu->AddItem("Parent", 1);
  parent_item->AddItem("Child", 2);

  root_menu->CallSpawnSubMenu(0);
  ContextMenu* sub_menu = root_menu->SubMenu();
  ASSERT_NE(sub_menu, nullptr);

  // Position mouse over the parent menu (outside the submenu).
  const Point parent_pt = root_menu->GetScreenRect().Center();
  app.SetMousePosForTest(parent_pt);
  app.RefreshMouseItem();
  ASSERT_TRUE(root_menu->MouseOver());
  ASSERT_FALSE(sub_menu->MouseOver());

  // Dispatching mouse down/up to the submenu while hovering parent_menu must
  // recognize the cursor is inside the hierarchy and keep the menu open.
  Message down(&app, WBM_LEFTBUTTONDOWN, sub_menu->GetGuid(), parent_pt.x,
               parent_pt.y);
  EXPECT_TRUE(static_cast<Widget*>(sub_menu)->MessageProc(down));
  EXPECT_FALSE(root_menu->MarkedForDeletion());
  EXPECT_FALSE(sub_menu->MarkedForDeletion());
  EXPECT_EQ(app.GetMouseCaptureItem(), root_menu);

  Message up(&app, WBM_LEFTBUTTONUP, sub_menu->GetGuid(), parent_pt.x,
             parent_pt.y);
  EXPECT_TRUE(static_cast<Widget*>(sub_menu)->MessageProc(up));
  EXPECT_FALSE(root_menu->MarkedForDeletion());
  EXPECT_FALSE(sub_menu->MarkedForDeletion());

  app.ReleaseCapture();
  app.FlushTrash();
}

TEST(ContextMenuTest, OnDrawWithNullApiDoesNotCrash) {
  TestContextMenuApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  TestContextMenu* menu =
      TestContextMenu::CreateForTest(app.GetRoot(), Rect(10, 10, 110, 110), 0);
  ASSERT_NE(menu, nullptr);
  menu->AddItem("Item", 1);
  menu->AddSeparator();

  app.Display(nullptr);

  DrawAPI api;
  api.SetParentCropRect(Rect(0, 0, 800, 600));
  api.SetCropRect(Rect(0, 0, 800, 600));
  app.Display(&api);

  app.FlushTrash();
}

}  // namespace
}  // namespace gui
