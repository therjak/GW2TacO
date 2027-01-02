#include <gtest/gtest.h>

#include <functional>
#include <memory>
#include <utility>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Point;
using math::Rect;

class TestApplication : public Application {
 public:
  void InitHeadlessRoot(const Rect& bounds = Rect(0, 0, 800, 600)) {
    SetRoot(Root::Create(bounds));
  }

  void SetMousePosForTest(Point pos) { mouse_pos_ = pos; }

  void RefreshMouseItem() { Application::UpdateMouseItem(); }

  void FlushTrash() { CleanTrash(); }

  void ResetUpdateMouseItemCount() { update_mouse_item_calls_ = 0; }

  void SetUpdateMouseItemCounter(int* external_counter) {
    external_update_mouse_item_counter_ = external_counter;
  }

  void SetOnUpdateMouseItem(std::function<void()> callback) {
    on_update_mouse_item_ = std::move(callback);
  }

  int UpdateMouseItemCalls() const { return update_mouse_item_calls_; }

 protected:
  void UpdateMouseItem() override {
    ++update_mouse_item_calls_;
    if (external_update_mouse_item_counter_) {
      ++(*external_update_mouse_item_counter_);
    }
    if (on_update_mouse_item_) {
      on_update_mouse_item_();
    }
    Application::UpdateMouseItem();
  }

 private:
  int update_mouse_item_calls_ = 0;
  int* external_update_mouse_item_counter_ = nullptr;
  std::function<void()> on_update_mouse_item_;
};

class TestWidget : public Widget {
 public:
  explicit TestWidget(std::function<void()> on_destroy = {})
      : on_destroy_(std::move(on_destroy)) {}

  using Widget::GetItemUnderMouse;

  ~TestWidget() override {
    if (on_destroy_) {
      on_destroy_();
    }
  }

  static TestWidget* CreateChild(Widget* parent, const Rect& pos,
                                 std::function<void()> on_destroy = {}) {
    auto widget = std::make_unique<TestWidget>(std::move(on_destroy));
    widget->Initialize(parent, pos);
    TestWidget* raw = widget.get();
    parent->AddChild(std::move(widget));
    return raw;
  }

  static std::unique_ptr<TestWidget> CreateOwned(
      Widget* parent, const Rect& pos, std::function<void()> on_destroy = {}) {
    auto widget = std::make_unique<TestWidget>(std::move(on_destroy));
    widget->Initialize(parent, pos);
    return widget;
  }

 private:
  std::function<void()> on_destroy_;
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

  void CallSpawnSubMenu(int32_t item_idx) { SpawnSubMenu(item_idx); }
};

TEST(WidgetTeardownTest, RemoveChildUnregistersSubtreeAndClearsState) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  bool panel_destroyed = false;
  bool leaf_destroyed = false;

  TestWidget* background =
      TestWidget::CreateChild(app.GetRoot(), Rect(0, 0, 200, 200));
  TestWidget* panel = TestWidget::CreateChild(
      app.GetRoot(), Rect(0, 0, 200, 200), [&] { panel_destroyed = true; });
  TestWidget* leaf = TestWidget::CreateChild(panel, Rect(10, 10, 100, 100),
                                             [&] { leaf_destroyed = true; });

  const WBGUID panel_guid = panel->GetGuid();
  const WBGUID leaf_guid = leaf->GetGuid();
  ASSERT_EQ(app.FindItemByGuid(panel_guid), panel);
  ASSERT_EQ(app.FindItemByGuid(leaf_guid), leaf);

  app.SetMousePosForTest(Point(50, 50));
  app.RefreshMouseItem();
  ASSERT_EQ(app.GetMouseItem(), leaf);

  app.SetCapture(leaf);
  ASSERT_EQ(app.GetMouseCaptureItem(), leaf);

  leaf->SetFocus();
  ASSERT_EQ(app.GetRoot()->GetChildInFocus(), panel);

  panel->MarkForDeletion();

  // Immediately after MarkForDeletion (before CleanTrash), the widget is
  // detached, trashed, and the entire subtree is unregistered.
  EXPECT_EQ(panel->GetParent(), nullptr);
  EXPECT_TRUE(panel->MarkedForDeletion());
  EXPECT_EQ(app.GetRoot()->GetChildInFocus(), nullptr);
  EXPECT_EQ(app.FindItemByGuid(panel_guid), nullptr);
  EXPECT_EQ(app.FindItemByGuid(leaf_guid), nullptr);
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(app.GetMouseItem(), background);
  EXPECT_FALSE(panel_destroyed);
  EXPECT_FALSE(leaf_destroyed);

  app.FlushTrash();
  EXPECT_TRUE(panel_destroyed);
  EXPECT_TRUE(leaf_destroyed);
}

TEST(WidgetTeardownTest, RemoveChildHandlesNullAndNullApp) {
  TestApplication app;
  app.InitHeadlessRoot();

  // Removing nullptr is a safe no-op.
  app.GetRoot()->RemoveChild(nullptr);

  // Removing a child from a parent without an Application destroys it directly.
  auto orphan_parent = TestWidget::CreateOwned(nullptr, Rect(0, 0, 100, 100));
  bool child_destroyed = false;
  TestWidget* child = TestWidget::CreateChild(
      orphan_parent.get(), Rect(0, 0, 50, 50), [&] { child_destroyed = true; });
  ASSERT_EQ(orphan_parent->GetApplication(), nullptr);

  orphan_parent->RemoveChild(child);
  EXPECT_TRUE(child_destroyed);
  EXPECT_EQ(orphan_parent->NumChildren(), 0u);
}

TEST(WidgetTeardownTest, MarkForDeletionIsSafeWhenDetachedOrCalledTwice) {
  TestApplication app;
  app.InitHeadlessRoot();

  // Calling MarkForDeletion on a detached widget is a safe no-op.
  auto detached = TestWidget::CreateOwned(nullptr, Rect(0, 0, 50, 50));
  detached->MarkForDeletion();

  // Calling MarkForDeletion twice on a child is safe because RemoveChild nulls
  // parent_.
  bool destroyed = false;
  TestWidget* child = TestWidget::CreateChild(
      app.GetRoot(), Rect(0, 0, 50, 50), [&] { destroyed = true; });
  child->MarkForDeletion();
  EXPECT_EQ(child->GetParent(), nullptr);
  child->MarkForDeletion();

  app.FlushTrash();
  EXPECT_TRUE(destroyed);
}

TEST(WidgetTeardownTest, UnRegisterSubtreeHandlesNull) {
  TestApplication app;
  app.InitHeadlessRoot();
  app.UnRegisterSubtree(nullptr);
}

TEST(WidgetTeardownTest, CleanTrashDrainsReentrantAdditions) {
  TestApplication app;
  app.InitHeadlessRoot();

  bool second_destroyed = false;
  TestWidget* second = TestWidget::CreateChild(
      app.GetRoot(), Rect(0, 0, 100, 100), [&] { second_destroyed = true; });

  bool first_destroyed = false;
  TestWidget* first =
      TestWidget::CreateChild(app.GetRoot(), Rect(0, 0, 100, 100), [&] {
        first_destroyed = true;
        second->MarkForDeletion();
      });

  first->MarkForDeletion();
  EXPECT_FALSE(first_destroyed);
  EXPECT_FALSE(second_destroyed);

  app.FlushTrash();
  EXPECT_TRUE(first_destroyed);
  EXPECT_TRUE(second_destroyed);
}

TEST(WidgetTeardownTest,
     WidgetDestructorClearsDescendantMouseAndCaptureBeforeNullingChildParents) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  TestWidget* background =
      TestWidget::CreateChild(app.GetRoot(), Rect(0, 0, 200, 200));

  // Attach container under root with a leaf child, then delete container
  // directly (not via RemoveChild) so ~Widget() itself runs
  // UnRegisterItem(container) while leaf is both hovered and captured.
  TestWidget* container =
      TestWidget::CreateChild(app.GetRoot(), Rect(0, 0, 200, 200));
  TestWidget* leaf =
      TestWidget::CreateChild(container, Rect(0, 0, 200, 200));

  const WBGUID container_guid = container->GetGuid();
  const WBGUID leaf_guid = leaf->GetGuid();

  // Point both mouse_item_ and mouse_capture_item_ to the descendant leaf.
  app.SetMousePosForTest(Point(50, 50));
  app.RefreshMouseItem();
  ASSERT_EQ(app.GetMouseItem(), leaf);

  app.SetCapture(leaf);
  ASSERT_EQ(app.GetMouseCaptureItem(), leaf);

  // Destroy container directly. ~Widget() must unregister container before
  // nulling leaf->parent_, so FindItemInParentTree(container) matches leaf.
  delete container;

  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(app.FindItemByGuid(container_guid), nullptr);
  EXPECT_EQ(app.FindItemByGuid(leaf_guid), nullptr);
  EXPECT_EQ(app.GetMouseItem(), background);
  EXPECT_EQ(app.FindItemByGuid(background->GetGuid()), background);
}

TEST(WidgetTeardownTest,
     ApplicationDestructorTearsDownRootAndTrashWithoutUpdatingMouseItem) {
  bool live_destroyed = false;
  bool reentrant_trashed_destroyed = false;
  bool already_trashed_destroyed = false;
  int update_calls_during_destroy = 0;

  {
    TestApplication app;
    app.InitHeadlessRoot(Rect(0, 0, 800, 600));

    TestWidget* already_trashed =
        TestWidget::CreateChild(app.GetRoot(), Rect(0, 0, 100, 100),
                                [&] { already_trashed_destroyed = true; });
    already_trashed->MarkForDeletion();

    // Attach reentrant_target as a child of live: ~TestWidget() on live is
    // guaranteed by C++ destruction order to run before ~Widget() destroys
    // live's children, so reentrant_target is alive and attached regardless of
    // std::vector::clear() element destruction order.
    TestWidget* reentrant_target = nullptr;
    TestWidget* live =
        TestWidget::CreateChild(app.GetRoot(), Rect(0, 0, 200, 200), [&] {
          live_destroyed = true;
          ASSERT_NE(reentrant_target, nullptr);
          EXPECT_FALSE(reentrant_trashed_destroyed);
          reentrant_target->MarkForDeletion();
          EXPECT_TRUE(reentrant_target->MarkedForDeletion());
        });

    reentrant_target =
        TestWidget::CreateChild(live, Rect(100, 100, 200, 200),
                                [&] { reentrant_trashed_destroyed = true; });

    app.SetMousePosForTest(Point(50, 50));
    app.RefreshMouseItem();
    ASSERT_EQ(app.GetMouseItem(), live);
    app.SetCapture(live);

    app.ResetUpdateMouseItemCount();
    app.SetUpdateMouseItemCounter(&update_calls_during_destroy);
  }

  EXPECT_TRUE(live_destroyed);
  EXPECT_TRUE(reentrant_trashed_destroyed);
  EXPECT_TRUE(already_trashed_destroyed);
  EXPECT_EQ(update_calls_during_destroy, 0);
}

TEST(WidgetTeardownTest, ContextMenuRepositionAndSubMenuSafeWhenDetached) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  TestContextMenu* menu =
      TestContextMenu::CreateForTest(app.GetRoot(), Rect(10, 10, 100, 100), 0);
  ContextItem* item = menu->AddItem("Parent Item", 1);
  item->AddItem("Sub Item", 2);

  static_cast<Widget*>(menu)->MarkForDeletion();
  ASSERT_EQ(menu->GetParent(), nullptr);
  ASSERT_TRUE(menu->MarkedForDeletion());

  // WBM_REPOSITION on a detached ContextMenu should return true without
  // dereferencing a null parent.
  Message reposition(&app, WBM_REPOSITION, menu->GetGuid(),
                     Rect(20, 20, 120, 120), true, false);
  EXPECT_TRUE(static_cast<Widget*>(menu)->MessageProc(reposition));

  // SpawnSubMenu on a detached ContextMenu should safely no-op.
  menu->CallSpawnSubMenu(0);

  app.FlushTrash();
}

TEST(WidgetTeardownTest,
     DirectDeleteOfAttachedChildDetachesFromParentWithoutDoubleFree) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  int destroy_count = 0;
  TestWidget* child = TestWidget::CreateChild(
      app.GetRoot(), Rect(0, 0, 100, 100), [&] { ++destroy_count; });
  const WBGUID child_guid = child->GetGuid();
  child->SetFocus();

  ASSERT_EQ(app.GetRoot()->NumChildren(), 1u);
  ASSERT_EQ(app.GetRoot()->GetChildInFocus(), child);
  ASSERT_EQ(app.FindItemByGuid(child_guid), child);

  // Directly deleting an attached child must release the parent's owning
  // unique_ptr before erasing it, avoiding recursive destruction/double-free.
  delete child;

  EXPECT_EQ(destroy_count, 1);
  EXPECT_EQ(app.GetRoot()->NumChildren(), 0u);
  EXPECT_EQ(app.GetRoot()->GetChildInFocus(), nullptr);
  EXPECT_EQ(app.FindItemByGuid(child_guid), nullptr);
}

TEST(WidgetTeardownTest, RemoveChildUnregistersSubtreeBeforeMovingToTrash) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  bool child_destroyed = false;
  TestWidget* child = TestWidget::CreateChild(
      app.GetRoot(), Rect(0, 0, 100, 100), [&] { child_destroyed = true; });
  const WBGUID child_guid = child->GetGuid();

  app.SetMousePosForTest(Point(50, 50));
  app.RefreshMouseItem();
  ASSERT_EQ(app.GetMouseItem(), child);

  bool saw_update_mouse_item = false;
  bool marked_for_deletion_during_unregister = true;
  app.SetOnUpdateMouseItem([&] {
    saw_update_mouse_item = true;
    // UnRegisterSubtree must already have unregistered child before
    // UpdateMouseItem, and child must not yet be in trash_ where CleanTrash
    // could free it mid-unregister.
    EXPECT_EQ(app.FindItemByGuid(child_guid), nullptr);
    marked_for_deletion_during_unregister = child->MarkedForDeletion();
    app.FlushTrash();
    EXPECT_FALSE(child_destroyed);
  });

  app.GetRoot()->RemoveChild(child);

  EXPECT_TRUE(saw_update_mouse_item);
  EXPECT_FALSE(marked_for_deletion_during_unregister);
  EXPECT_FALSE(child_destroyed);
  EXPECT_TRUE(child->MarkedForDeletion());

  app.SetOnUpdateMouseItem({});
  app.FlushTrash();
  EXPECT_TRUE(child_destroyed);
}

class HoverCallbackWidget : public Widget {
 public:
  static HoverCallbackWidget* CreateChild(Widget* parent, const Rect& pos) {
    auto widget = std::make_unique<HoverCallbackWidget>();
    widget->Initialize(parent, pos);
    HoverCallbackWidget* raw = widget.get();
    parent->AddChild(std::move(widget));
    return raw;
  }

  void SetOnEnter(std::function<void()> cb) { on_enter_ = std::move(cb); }
  void SetOnLeave(std::function<void()> cb) { on_leave_ = std::move(cb); }

  int enter_count() const { return enter_count_; }
  int leave_count() const { return leave_count_; }

  void OnMouseEnter() override {
    ++enter_count_;
    if (on_enter_) on_enter_();
  }

  void OnMouseLeave() override {
    ++leave_count_;
    if (on_leave_) on_leave_();
  }

 private:
  int enter_count_ = 0;
  int leave_count_ = 0;
  std::function<void()> on_enter_;
  std::function<void()> on_leave_;
};

TEST(WidgetTeardownTest,
     UpdateMouseItemHandlesSelfDestructionInOnMouseLeaveAndNotifiesParent) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  HoverCallbackWidget* old_parent =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(0, 0, 100, 100));
  HoverCallbackWidget* old_leaf =
      HoverCallbackWidget::CreateChild(old_parent, Rect(0, 0, 100, 100));
  HoverCallbackWidget* other =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(200, 0, 300, 100));

  app.SetMousePosForTest(Point(50, 50));
  app.RefreshMouseItem();
  ASSERT_EQ(app.GetMouseItem(), old_leaf);

  const WBGUID leaf_guid = old_leaf->GetGuid();
  old_leaf->SetOnLeave([&] {
    old_leaf->MarkForDeletion();
    app.FlushTrash();
  });

  app.SetMousePosForTest(Point(250, 50));
  app.RefreshMouseItem();

  EXPECT_EQ(app.FindItemByGuid(leaf_guid), nullptr);
  EXPECT_EQ(old_parent->leave_count(), 1);
  EXPECT_EQ(other->enter_count(), 1);
  EXPECT_EQ(app.GetMouseItem(), other);
}

TEST(WidgetTeardownTest,
     UpdateMouseItemSkipsOnMouseEnterForWidgetDestroyedDuringOnMouseLeave) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  HoverCallbackWidget* old_widget =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(0, 0, 100, 100));
  HoverCallbackWidget* fallback =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(200, 0, 300, 100));
  HoverCallbackWidget* target =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(200, 0, 300, 100));

  bool target_entered = false;
  target->SetOnEnter([&] { target_entered = true; });

  app.SetMousePosForTest(Point(50, 50));
  app.RefreshMouseItem();
  ASSERT_EQ(app.GetMouseItem(), old_widget);
  ASSERT_EQ(fallback->enter_count(), 0);

  const WBGUID target_guid = target->GetGuid();
  old_widget->SetOnLeave([&] {
    target->MarkForDeletion();
    app.FlushTrash();
  });

  app.SetMousePosForTest(Point(250, 50));
  app.RefreshMouseItem();

  EXPECT_EQ(app.FindItemByGuid(target_guid), nullptr);
  EXPECT_FALSE(target_entered);
  EXPECT_EQ(fallback->enter_count(), 1);
  EXPECT_EQ(app.GetMouseItem(), fallback);
}

TEST(WidgetTeardownTest,
     UpdateMouseItemSkipsDestroyedParentDuringOnMouseLeave) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  HoverCallbackWidget* old_parent =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(0, 0, 100, 100));
  HoverCallbackWidget* old_leaf =
      HoverCallbackWidget::CreateChild(old_parent, Rect(0, 0, 100, 100));
  HoverCallbackWidget* other =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(200, 0, 300, 100));

  bool parent_left = false;
  old_parent->SetOnLeave([&] { parent_left = true; });

  app.SetMousePosForTest(Point(50, 50));
  app.RefreshMouseItem();
  ASSERT_EQ(app.GetMouseItem(), old_leaf);

  const WBGUID parent_guid = old_parent->GetGuid();
  old_leaf->SetOnLeave([&] {
    old_parent->MarkForDeletion();
    app.FlushTrash();
  });

  app.SetMousePosForTest(Point(250, 50));
  app.RefreshMouseItem();

  EXPECT_EQ(app.FindItemByGuid(parent_guid), nullptr);
  EXPECT_FALSE(parent_left);
  EXPECT_EQ(other->enter_count(), 1);
  EXPECT_EQ(app.GetMouseItem(), other);
}

TEST(WidgetTeardownTest,
     UpdateMouseItemReconcilesWidgetAddedDuringOnMouseEnter) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  HoverCallbackWidget* base =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(0, 0, 100, 100));
  HoverCallbackWidget* overlay = nullptr;

  base->SetOnEnter([&] {
    if (!overlay) {
      overlay = HoverCallbackWidget::CreateChild(base, Rect(0, 0, 100, 100));
    }
  });

  app.SetMousePosForTest(Point(50, 50));
  app.RefreshMouseItem();

  ASSERT_NE(overlay, nullptr);
  EXPECT_EQ(base->enter_count(), 1);
  EXPECT_EQ(overlay->enter_count(), 1);
  EXPECT_EQ(app.GetMouseItem(), overlay);
}

TEST(WidgetTeardownTest,
     RemovingHoveredChildDoesNotDuplicateOnMouseEnterOnSurvivingParent) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  HoverCallbackWidget* parent =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(0, 0, 200, 200));
  HoverCallbackWidget* sibling =
      HoverCallbackWidget::CreateChild(parent, Rect(0, 0, 200, 200));
  HoverCallbackWidget* top_child =
      HoverCallbackWidget::CreateChild(parent, Rect(0, 0, 200, 200));

  app.SetMousePosForTest(Point(50, 50));
  app.RefreshMouseItem();
  ASSERT_EQ(app.GetMouseItem(), top_child);
  ASSERT_EQ(parent->enter_count(), 1);
  ASSERT_EQ(sibling->enter_count(), 0);

  // Removing top_child via MarkForDeletion() reveals sibling underneath;
  // parent stayed hovered and must not receive a duplicate OnMouseEnter().
  top_child->MarkForDeletion();
  EXPECT_EQ(app.GetMouseItem(), sibling);
  EXPECT_EQ(sibling->enter_count(), 1);
  EXPECT_EQ(parent->enter_count(), 1);
  EXPECT_EQ(parent->leave_count(), 0);

  // Direct delete of sibling leaves mouse over parent itself; parent still
  // must not receive a duplicate OnMouseEnter().
  delete sibling;
  EXPECT_EQ(app.GetMouseItem(), parent);
  EXPECT_EQ(parent->enter_count(), 1);
  EXPECT_EQ(parent->leave_count(), 0);

  app.FlushTrash();
}

class TransparentHoverContainer : public HoverCallbackWidget {
 public:
  static TransparentHoverContainer* CreateChild(Widget* parent,
                                                const Rect& pos) {
    auto widget = std::make_unique<TransparentHoverContainer>();
    widget->Initialize(parent, pos);
    TransparentHoverContainer* raw = widget.get();
    parent->AddChild(std::move(widget));
    return raw;
  }

  bool IsMouseTransparent(const Point& /*client_point*/,
                          MessageType /*message_type*/) override {
    return true;
  }
};

TEST(WidgetTeardownTest,
     RemovingHoveredChildFiresOnMouseLeaveOnTransparentSurvivingParent) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  HoverCallbackWidget* background =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(0, 0, 200, 200));
  TransparentHoverContainer* transparent_parent =
      TransparentHoverContainer::CreateChild(app.GetRoot(),
                                             Rect(0, 0, 200, 200));
  HoverCallbackWidget* opaque_child = HoverCallbackWidget::CreateChild(
      transparent_parent, Rect(0, 0, 200, 200));

  app.SetMousePosForTest(Point(50, 50));
  app.RefreshMouseItem();
  ASSERT_EQ(app.GetMouseItem(), opaque_child);
  ASSERT_EQ(transparent_parent->enter_count(), 1);
  ASSERT_EQ(transparent_parent->leave_count(), 0);

  // Removing opaque_child causes hit-testing to fall through
  // transparent_parent onto background; transparent_parent must receive
  // OnMouseLeave().
  opaque_child->MarkForDeletion();
  EXPECT_EQ(app.GetMouseItem(), background);
  EXPECT_EQ(transparent_parent->leave_count(), 1);
  EXPECT_EQ(background->enter_count(), 1);

  app.FlushTrash();
}

TEST(WidgetTeardownTest,
     RemoveChildHandlesParentDestroyedDuringUnRegisterSubtree) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  HoverCallbackWidget* background =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(0, 0, 200, 200));
  TransparentHoverContainer* transparent_parent =
      TransparentHoverContainer::CreateChild(app.GetRoot(),
                                             Rect(0, 0, 200, 200));
  HoverCallbackWidget* opaque_child = HoverCallbackWidget::CreateChild(
      transparent_parent, Rect(0, 0, 200, 200));
  const WBGUID child_guid = opaque_child->GetGuid();
  const WBGUID parent_guid = transparent_parent->GetGuid();

  app.SetMousePosForTest(Point(50, 50));
  app.RefreshMouseItem();
  ASSERT_EQ(app.GetMouseItem(), opaque_child);

  bool parent_left = false;
  transparent_parent->SetOnLeave([&] {
    parent_left = true;
    // Destroy transparent_parent synchronously while its RemoveChild() is still
    // on the call stack inside UnRegisterSubtree().
    transparent_parent->MarkForDeletion();
    app.FlushTrash();
  });

  transparent_parent->RemoveChild(opaque_child);

  EXPECT_TRUE(parent_left);
  EXPECT_EQ(app.FindItemByGuid(parent_guid), nullptr);
  EXPECT_EQ(app.FindItemByGuid(child_guid), nullptr);
  EXPECT_EQ(app.GetMouseItem(), background);

  app.FlushTrash();
}

TEST(WidgetTeardownTest, AddToTrashIgnoresNullAndTransfersOwnership) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  // Passing nullptr must be a safe no-op.
  app.AddToTrash(nullptr);
  app.FlushTrash();

  auto orphan = std::make_unique<HoverCallbackWidget>();
  orphan->Initialize(app.GetRoot(), Rect(0, 0, 50, 50));
  Widget* raw = orphan.get();
  const WBGUID raw_guid = raw->GetGuid();
  HoverCallbackWidget* child =
      HoverCallbackWidget::CreateChild(raw, Rect(0, 0, 25, 25));
  const WBGUID child_guid = child->GetGuid();

  ASSERT_EQ(app.FindItemByGuid(raw_guid), raw);
  ASSERT_EQ(app.FindItemByGuid(child_guid), child);
  app.SetCapture(child);
  ASSERT_EQ(app.GetMouseCaptureItem(), child);

  app.AddToTrash(std::move(orphan));
  EXPECT_EQ(orphan, nullptr);
  EXPECT_TRUE(raw->MarkedForDeletion());
  EXPECT_TRUE(child->MarkedForDeletion());
  EXPECT_EQ(app.FindItemByGuid(raw_guid), nullptr);
  EXPECT_EQ(app.FindItemByGuid(child_guid), nullptr);
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);

  app.FlushTrash();
}

TEST(WidgetTeardownTest,
     AddToTrashMarksSubtreeForDeletionBeforeUnRegisterSubtree) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto orphan = std::make_unique<HoverCallbackWidget>();
  orphan->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  HoverCallbackWidget* raw = orphan.get();
  HoverCallbackWidget* child =
      HoverCallbackWidget::CreateChild(raw, Rect(0, 0, 50, 50));

  app.SetMousePosForTest(Point(25, 25));
  app.RefreshMouseItem();

  bool saw_update_mouse_item = false;
  bool raw_marked_during_unregister = false;
  bool child_marked_during_unregister = false;
  app.SetOnUpdateMouseItem([&] {
    saw_update_mouse_item = true;
    raw_marked_during_unregister = raw->MarkedForDeletion();
    child_marked_during_unregister = child->MarkedForDeletion();
  });

  app.AddToTrash(std::move(orphan));

  EXPECT_TRUE(saw_update_mouse_item);
  EXPECT_TRUE(raw_marked_during_unregister);
  EXPECT_TRUE(child_marked_during_unregister);

  app.SetOnUpdateMouseItem({});
  app.FlushTrash();
}

TEST(WidgetTeardownTest, MarkedForDeletionPropagatesToDescendants) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  HoverCallbackWidget* parent =
      HoverCallbackWidget::CreateChild(app.GetRoot(), Rect(0, 0, 200, 200));
  HoverCallbackWidget* child =
      HoverCallbackWidget::CreateChild(parent, Rect(0, 0, 100, 100));
  HoverCallbackWidget* grandchild =
      HoverCallbackWidget::CreateChild(child, Rect(0, 0, 50, 50));

  EXPECT_FALSE(parent->MarkedForDeletion());
  EXPECT_FALSE(child->MarkedForDeletion());
  EXPECT_FALSE(grandchild->MarkedForDeletion());

  parent->MarkForDeletion();

  EXPECT_TRUE(parent->MarkedForDeletion());
  EXPECT_TRUE(child->MarkedForDeletion());
  EXPECT_TRUE(grandchild->MarkedForDeletion());

  app.FlushTrash();
}

TEST(WidgetTeardownTest,
     UnRegisterItemUsesCachedScreenRectWithoutVirtualDispatchInDestructor) {
  class OverrideScreenRectWidget : public Widget {
   public:
    explicit OverrideScreenRectWidget(int* get_screen_rect_calls)
        : get_screen_rect_calls_(get_screen_rect_calls) {}

    math::Rect GetScreenRect() const override {
      ++(*get_screen_rect_calls_);
      return Widget::GetScreenRect();
    }

   private:
    int* get_screen_rect_calls_;
  };

  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  int get_screen_rect_calls = 0;
  auto widget =
      std::make_unique<OverrideScreenRectWidget>(&get_screen_rect_calls);
  widget->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  OverrideScreenRectWidget* raw = widget.get();
  app.GetRoot()->AddChild(std::move(widget));

  // Position mouse inside widget so UnRegisterItem checks screen_rect_.
  app.SetMousePosForTest(Point(50, 50));
  get_screen_rect_calls = 0;

  // Direct delete triggers ~Widget() -> app_->UnRegisterItem(this).
  delete raw;

  EXPECT_EQ(get_screen_rect_calls, 0);
  EXPECT_EQ(app.GetMouseItem(), app.GetRoot());
}

TEST(WidgetTeardownTest, DetachedSubtreeTraversalDefersSiblingDestruction) {
  class CallbackWidget : public Widget {
   public:
    explicit CallbackWidget(std::function<void()> on_hit_test,
                            std::function<void()> on_destroy = {})
        : on_hit_test_(std::move(on_hit_test)),
          on_destroy_(std::move(on_destroy)) {}

    ~CallbackWidget() override {
      if (on_destroy_) on_destroy_();
    }

    bool IsMouseTransparent(const math::Point& pt, MessageType msg) override {
      if (on_hit_test_) on_hit_test_();
      return true;
    }

   private:
    std::function<void()> on_hit_test_;
    std::function<void()> on_destroy_;
  };

  auto root = TestWidget::CreateOwned(nullptr, Rect(0, 0, 200, 200));
  ASSERT_EQ(root->GetApplication(), nullptr);

  bool sibling_destroyed = false;
  bool sibling_hit_tested = false;
  auto sibling_owned = std::make_unique<CallbackWidget>(
      [&] { sibling_hit_tested = true; }, [&] { sibling_destroyed = true; });
  sibling_owned->Initialize(root.get(), Rect(0, 0, 200, 200));
  Widget* sibling = sibling_owned.get();
  root->AddChild(std::move(sibling_owned));

  bool sibling_destroyed_during_callback = false;
  auto killer_owned = std::make_unique<CallbackWidget>([&] {
    sibling->MarkForDeletion();
    sibling_destroyed_during_callback = sibling_destroyed;
  });
  killer_owned->Initialize(root.get(), Rect(0, 0, 200, 200));
  root->AddChild(std::move(killer_owned));

  // GetItemUnderMouse iterates children in reverse, visiting killer before
  // sibling. Sibling removal must be deferred until traversal completes so
  // checking sibling->MarkedForDeletion() does not use-after-free.
  Widget* hit =
      root->GetItemUnderMouse(Point(50, 50), Rect(0, 0, 200, 200), WBM_MOUSEMOVE);
  EXPECT_EQ(hit, root.get());
  EXPECT_FALSE(sibling_destroyed_during_callback);
  EXPECT_FALSE(sibling_hit_tested);
  EXPECT_TRUE(sibling_destroyed);
  EXPECT_EQ(root->NumChildren(), 1u);
}

TEST(WidgetTeardownTest, DetachedSubtreeTraversalDefersParentDestruction) {
  class CallbackWidget : public Widget {
   public:
    explicit CallbackWidget(std::function<void()> on_hit_test)
        : on_hit_test_(std::move(on_hit_test)) {}

    bool IsMouseTransparent(const math::Point& pt, MessageType msg) override {
      if (on_hit_test_) on_hit_test_();
      return true;
    }

   private:
    std::function<void()> on_hit_test_;
  };

  auto outer = TestWidget::CreateOwned(nullptr, Rect(0, 0, 200, 200));
  ASSERT_EQ(outer->GetApplication(), nullptr);

  bool inner_destroyed = false;
  TestWidget* inner = TestWidget::CreateChild(
      outer.get(), Rect(0, 0, 200, 200), [&] { inner_destroyed = true; });

  bool inner_destroyed_during_callback = false;
  auto child_owned = std::make_unique<CallbackWidget>([&] {
    inner->MarkForDeletion();
    inner_destroyed_during_callback = inner_destroyed;
  });
  child_owned->Initialize(inner, Rect(0, 0, 200, 200));
  inner->AddChild(std::move(child_owned));

  Widget* hit = outer->GetItemUnderMouse(Point(50, 50), Rect(0, 0, 200, 200),
                                         WBM_MOUSEMOVE);
  EXPECT_EQ(hit, outer.get());
  EXPECT_FALSE(inner_destroyed_during_callback);
  EXPECT_TRUE(inner_destroyed);
  EXPECT_EQ(outer->NumChildren(), 0u);
}

}  // namespace
}  // namespace gui
