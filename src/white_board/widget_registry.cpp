module;

#include <tchar.h>

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

module whiteboard;

import :gui_item;
import :input_router;
import :root;
import :widget_registry;
import math;

namespace gui {

using math::Point;

WidgetRegistry::~WidgetRegistry() { Clear(); }

void WidgetRegistry::SetRoot(std::unique_ptr<Root> root, Application* owner) {
  root_ = std::move(root);
  if (root_) root_->SetApplication(owner);
}

Widget* WidgetRegistry::FindItemByGuid(WBGUID guid, const TCHAR* type) const {
  if (auto it = items_.find(guid); it != items_.end()) {
    Widget* item = it->second;
    return (!type || item->InstanceOf(type)) ? item : nullptr;
  }
  return nullptr;
}

Widget* WidgetRegistry::ResolveItem(WBGUID guid) const {
  if (guid == 0) return nullptr;
  if (root_ && guid == root_->GetGuid()) return root_.get();
  return FindItemByGuid(guid);
}

bool WidgetRegistry::RegisterItem(Widget* item, const Point& mouse_pos) {
  if (!item) return false;
  items_[item->GetGuid()] = item;
  return item->GetScreenRect().Contains(mouse_pos);
}

bool WidgetRegistry::UnRegisterItem(Widget* item, InputRouter* router,
                                    const Point& mouse_pos) {
  if (!item) return false;

  Widget* capture = router ? ResolveItem(router->GetMouseCaptureGuid()) : nullptr;
  if (capture && (capture == item || capture->FindItemInParentTree(item))) {
    router->SetMouseCaptureGuid(0);
  }

  Widget* current_mouse =
      router ? ResolveItem(router->GetMouseItemGuid()) : nullptr;
  const bool was_mouse_item =
      current_mouse &&
      (current_mouse == item || current_mouse->FindItemInParentTree(item));

  Widget* current_focus =
      router ? ResolveItem(router->GetFocusedItemGuid()) : nullptr;
  const bool was_focused_item =
      current_focus &&
      (current_focus == item || current_focus->FindItemInParentTree(item));

  items_.erase(item->GetGuid());

  if (was_focused_item) {
    Widget* surviving = item->GetParent();
    if (surviving && ResolveItem(surviving->GetGuid()) != surviving) {
      surviving = nullptr;
    }
    router->SetFocusedItemGuid(surviving ? surviving->GetGuid() : 0);
  }

  if (was_mouse_item) {
    Widget* surviving = item->GetParent();
    if (surviving && ResolveItem(surviving->GetGuid()) != surviving) {
      surviving = nullptr;
    }
    router->SetMouseItemGuid(surviving ? surviving->GetGuid() : 0);
  }

  // Read cached screen_rect_ directly rather than calling virtual
  // GetScreenRect(), as UnRegisterItem() is invoked from ~Widget().
  return was_mouse_item || item->screen_rect_.Contains(mouse_pos);
}

bool WidgetRegistry::UnRegisterSubtree(Widget* item, Widget* surviving_parent,
                                       InputRouter* router,
                                       const Point& mouse_pos) {
  if (!item) return false;

  if (!surviving_parent) {
    surviving_parent = item->GetParent();
  }

  Widget* const capture =
      router ? ResolveItem(router->GetMouseCaptureGuid()) : nullptr;
  if (capture && (capture == item || capture->FindItemInParentTree(item))) {
    router->SetMouseCaptureGuid(0);
  }

  Widget* const current_mouse =
      router ? ResolveItem(router->GetMouseItemGuid()) : nullptr;
  bool was_mouse_item =
      current_mouse &&
      (current_mouse == item || current_mouse->FindItemInParentTree(item));
  if (was_mouse_item) {
    router->SetMouseItemGuid(0);
  }

  Widget* const current_focus =
      router ? ResolveItem(router->GetFocusedItemGuid()) : nullptr;
  bool was_focused_item =
      current_focus &&
      (current_focus == item || current_focus->FindItemInParentTree(item));
  if (was_focused_item) {
    router->SetFocusedItemGuid(0);
  }

  bool any_erased = false;
  bool contained_mouse = false;

  auto unregister_node = [&](auto&& self, Widget* node) -> void {
    if (!node) return;
    if (node == capture) {
      router->SetMouseCaptureGuid(0);
    }
    if (node == current_mouse) {
      router->SetMouseItemGuid(0);
      was_mouse_item = true;
    }
    if (node == current_focus) {
      router->SetFocusedItemGuid(0);
      was_focused_item = true;
    }

    if (items_.erase(node->GetGuid()) > 0) {
      any_erased = true;
    }

    if (node->GetScreenRect().Contains(mouse_pos)) {
      contained_mouse = true;
    }

    const uint32_t count = node->NumChildren();
    for (uint32_t i = 0; i < count; ++i) {
      self(self, node->GetChild(i));
    }
  };

  unregister_node(unregister_node, item);

  if (was_mouse_item || was_focused_item) {
    if (surviving_parent &&
        ResolveItem(surviving_parent->GetGuid()) != surviving_parent) {
      surviving_parent = nullptr;
    }
    if (was_mouse_item) {
      router->SetMouseItemGuid(surviving_parent ? surviving_parent->GetGuid()
                                                : 0);
    }
    if (was_focused_item) {
      router->SetFocusedItemGuid(surviving_parent ? surviving_parent->GetGuid()
                                                  : 0);
    }
  }

  return was_mouse_item || (any_erased && contained_mouse);
}

bool WidgetRegistry::AddToTrash(std::unique_ptr<Widget> item,
                                InputRouter* router, const Point& mouse_pos) {
  if (!item) return false;
  item->MarkSubtreeForDeletion();
  const bool needs_hover =
      UnRegisterSubtree(item.get(), nullptr, router, mouse_pos);
  trash_.emplace_back(std::move(item));
  return needs_hover;
}

void WidgetRegistry::CleanTrash() {
  while (!trash_.empty()) {
    std::vector<std::unique_ptr<Widget>> local_trash;
    std::swap(local_trash, trash_);
    for (auto i = local_trash.size(); i > 0; --i) {
      local_trash[i - 1].reset();
    }
  }
}

void WidgetRegistry::Clear() {
  root_.reset();
  CleanTrash();
  items_.clear();
}

}  // namespace gui
