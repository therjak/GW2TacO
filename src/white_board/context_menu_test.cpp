#include <gtest/gtest.h>

#include <memory>
#include <utility>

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

  void SetMousePosForTest(Point pos) { mouse_pos_ = pos; }
  void RefreshMouseItem() { Application::UpdateMouseItem(); }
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
  EXPECT_EQ(menu->GetItem(10), first);
  EXPECT_EQ(menu->GetItem(20), second);
  EXPECT_EQ(menu->GetItem(999), nullptr);

  // Sub-items are reachable via the spawned submenu's GetItem().
  first->AddItem("Nested", 30);
  menu->CallSpawnSubMenu(0);
  ContextMenu* sub_menu = menu->SubMenu();
  ASSERT_NE(sub_menu, nullptr);
  EXPECT_NE(sub_menu->GetItem(30), nullptr);
  EXPECT_EQ(sub_menu->GetItem(999), nullptr);
}

}  // namespace
}  // namespace gui
