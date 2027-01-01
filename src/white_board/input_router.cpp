module;

#include <cstdint>
#include <vector>

module whiteboard;

import :application;
import :gui_item;
import :input_router;
import :message_enum;
import math;

namespace gui {

using math::Point;

void InputRouter::Reset() {
  mouse_capture_item_guid_ = 0;
  mouse_item_guid_ = 0;
  focused_item_guid_ = 0;
  ClearButtonsAndRepeat();
}

void InputRouter::OnMouseButtonDown(MouseClickRepeatMode mode, int64_t now_ms,
                                    int32_t initial_delay_ms) {
  switch (mode) {
    case MouseClickRepeatMode::WB_MCR_LEFT:
      left_ = true;
      break;
    case MouseClickRepeatMode::WB_MCR_RIGHT:
      right_ = true;
      break;
    case MouseClickRepeatMode::WB_MCR_MIDDLE:
      middle_ = true;
      break;
    case MouseClickRepeatMode::WB_MCR_OFF:
      return;
  }
  click_repeater_mode_ = mode;
  next_repeated_click_time_ = now_ms + static_cast<int64_t>(initial_delay_ms);
}

bool InputRouter::OnMouseButtonUp(MouseClickRepeatMode mode) {
  switch (mode) {
    case MouseClickRepeatMode::WB_MCR_LEFT:
      left_ = false;
      break;
    case MouseClickRepeatMode::WB_MCR_RIGHT:
      right_ = false;
      break;
    case MouseClickRepeatMode::WB_MCR_MIDDLE:
      middle_ = false;
      break;
    case MouseClickRepeatMode::WB_MCR_OFF:
      break;
  }
  if (click_repeater_mode_ == mode) {
    click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_OFF;
  }
  return !left_ && !right_ && !middle_;
}

MessageType InputRouter::PollClickRepeat(int64_t now_ms,
                                         int32_t repeat_interval_ms) {
  if (click_repeater_mode_ == MouseClickRepeatMode::WB_MCR_OFF) {
    return WBM_NONE;
  }
  if (now_ms <= next_repeated_click_time_) {
    return WBM_NONE;
  }

  next_repeated_click_time_ = now_ms + static_cast<int64_t>(repeat_interval_ms);
  switch (click_repeater_mode_) {
    case MouseClickRepeatMode::WB_MCR_LEFT:
      return WBM_LEFTBUTTONREPEAT;
    case MouseClickRepeatMode::WB_MCR_RIGHT:
      return WBM_RIGHTBUTTONREPEAT;
    case MouseClickRepeatMode::WB_MCR_MIDDLE:
      return WBM_MIDDLEBUTTONREPEAT;
    case MouseClickRepeatMode::WB_MCR_OFF:
      return WBM_NONE;
  }
  return WBM_NONE;
}

void InputRouter::ClearButtonsAndRepeat() {
  left_ = false;
  right_ = false;
  middle_ = false;
  click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_OFF;
}

Widget* InputRouter::SetCapture(Application& app, Widget* capturer,
                                bool destroying) {
  Widget* old = app.ResolveItem(mouse_capture_item_guid_);
  if (capturer && capturer->MarkedForDeletion()) {
    return old;
  }
  mouse_capture_item_guid_ = capturer ? capturer->GetGuid() : 0;
  if (old && old != capturer && !destroying && !old->MarkedForDeletion()) {
    old->OnCaptureLost();
  }
  return old;
}

bool InputRouter::ReleaseCapture(Application& app, bool destroying) {
  Widget* old = app.ResolveItem(mouse_capture_item_guid_);
  mouse_capture_item_guid_ = 0;
  if (old && !destroying && !old->MarkedForDeletion()) {
    old->OnCaptureLost();
  }
  return true;
}

void InputRouter::OnCancelInput(Application& app, bool destroying,
                                bool release_os_capture) {
  ClearButtonsAndRepeat();
  ReleaseCapture(app, destroying);
  if (release_os_capture) {
    app.ReleaseOSMouseCapture();
  }
}

void InputRouter::UpdateHover(Application& app, const Point& mouse_pos,
                              bool destroying) {
  if (destroying) return;
  if (updating_mouse_item_) {
    mouse_item_update_pending_ = true;
    return;
  }

  updating_mouse_item_ = true;
  struct UpdateGuard {
    bool& active;
    ~UpdateGuard() { active = false; }
  } guard{updating_mouse_item_};

  constexpr int kMaxMouseUpdatePasses = 16;
  for (int pass = 0; pass < kMaxMouseUpdatePasses; ++pass) {
    mouse_item_update_pending_ = false;
    if (app.destroying_) break;

    Widget* const mouse_item_old = app.ResolveItem(mouse_item_guid_);
    Widget* const mouse_item_new =
        app.GetItemUnderMouse(mouse_pos, WBM_MOUSEMOVE);
    mouse_item_guid_ = mouse_item_new ? mouse_item_new->GetGuid() : 0;

    if (mouse_item_new != mouse_item_old) {
      std::vector<WBGUID> leave_guids;
      for (Widget* old_item = mouse_item_old; old_item;
           old_item = old_item->GetParent()) {
        if (!mouse_item_new ||
            !mouse_item_new->FindItemInParentTree(old_item)) {
          leave_guids.push_back(old_item->GetGuid());
        }
      }

      std::vector<WBGUID> enter_guids;
      for (Widget* new_item = mouse_item_new; new_item;
           new_item = new_item->GetParent()) {
        if (!mouse_item_old ||
            !mouse_item_old->FindItemInParentTree(new_item)) {
          enter_guids.push_back(new_item->GetGuid());
        }
      }

      for (WBGUID guid : leave_guids) {
        if (app.destroying_) break;
        Widget* item = app.ResolveItem(guid);
        if (!item || item->MarkedForDeletion()) continue;
        item->OnMouseLeave();
      }

      for (WBGUID guid : enter_guids) {
        if (app.destroying_) break;
        Widget* item = app.ResolveItem(guid);
        if (!item || item->MarkedForDeletion()) continue;
        item->OnMouseEnter();
      }
    }

    if (!mouse_item_update_pending_) break;
  }
}

}  // namespace gui
