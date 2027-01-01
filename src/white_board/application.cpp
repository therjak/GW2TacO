module;

#include <windows.h>

#include <algorithm>
#include <charconv>
#include <clocale>
#include <cstdio>
#include <filesystem>
#include <format>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/base/color.h"
#include "src/base/file_list.h"
#include "src/base/logger.h"
#include "src/base/ring_buffer.h"
#include "src/base/string_format.h"
#include "src/base/timer.h"
#include "src/core2/enums.h"
#include "src/core2/window_handler.h"
#include "src/util/png_decompressor.h"

module whiteboard;

import :application;
import :box;
import :button;
import :gui_item;
import :label;
import :text_box;
import :window;
import file_io;
import math;
import xml;

using math::Point;
using math::Rect;
using renderer::WindowHandlerPlatform;

namespace gui {

Application::Application()
    : WindowHandlerPlatform(),
      draw_api_(std::make_unique<DrawAPI>()),
      last_frame_time_(0),
      mouse_capture_item_guid_(0),
      mouse_item_guid_(0),
      focused_item_guid_(0),
      skin_(std::make_unique<Skin>()),
      root_(nullptr),
      default_font_(nullptr),
      alt_(false),
      ctrl_(false),
      shift_(false),
      left_(false),
      middle_(false),
      right_(false),
      vsync_(true),
      click_repeater_mode_(MouseClickRepeatMode::WB_MCR_OFF) {
  mouse_pos_ = Point(-1, -1);

  // initialize default factory calls

  RegisterUIFactoryCallback("window", Window::Factory);
  RegisterUIFactoryCallback("button", Button::Factory);
  RegisterUIFactoryCallback("box", Box::Factory);
  RegisterUIFactoryCallback("label", Label::Factory);
  RegisterUIFactoryCallback("textbox", TextBox::Factory);
}

Application::~Application() {
  destroying_ = true;
  mouse_capture_item_guid_ = 0;
  mouse_item_guid_ = 0;
  focused_item_guid_ = 0;
  root_.reset();
  CleanTrash();
  items_.clear();
  fonts_.clear();
  skin_.reset();
  atlas_.reset();
  draw_api_.reset();
  layout_repository_.clear();
}

bool Application::SendMessageToItem(const Message& message, Widget* Target) {
  if (root_ && message.GetTarget() == root_->GetGuid()) {
    Target = root_.get();
  }

  if (!Target) {
    return false;
  }

  std::vector<WBGUID> message_path;
  while (Target) {
    message_path.push_back(Target->GetGuid());
    Target = Target->GetParent();
  }

  for (size_t i = message_path.size(); i > 0; --i) {
    Widget* item = ResolveItem(message_path[i - 1]);
    if (!item || item->MarkedForDeletion()) continue;
    if (item->MessageProc(message)) return true;
  }

  return false;
}

void Application::ProcessMessage(Message& message) {
  if (message.GetTarget()) {
    Widget* Target = FindItemByGuid(message.GetTarget());
    SendMessageToItem(message, Target);
    return;
  }

  // handle messages created by mouse events
  if (message.IsMouseMessage()) {
    if (message.Get() != WBM_MOUSEWHEEL) {
      const Point msg_pos = Point(message.GetPosition());
      if (msg_pos != mouse_pos_ || message.Get() == WBM_MOUSEMOVE) {
        mouse_pos_ = msg_pos;
        UpdateMouseItem();
      }
    }

    if (message.Get() == WBM_LEFTBUTTONDOWN) {
      left_down_pos_ = Point(message.GetPosition());
    }
    if (message.Get() == WBM_RIGHTBUTTONDOWN) {
      right_down_pos_ = Point(message.GetPosition());
    }
    if (message.Get() == WBM_MIDDLEBUTTONDOWN) {
      mid_down_pos_ = Point(message.GetPosition());
    }

    if (Widget* capture = GetMouseCaptureItem()) {
      if (capture->MarkedForDeletion()) {
        mouse_capture_item_guid_ = 0;
      } else {
        // mouse messages are captured by this item, send
        // them directly there
        capture->MessageProc(message);
        return;
      }
    }

    Widget* mi = GetItemUnderMouse(mouse_pos_, message.Get());

    if (mi) {
      // handle focus change
      if (message.Get() == WBM_LEFTBUTTONDOWN ||
          message.Get() == WBM_MIDDLEBUTTONDOWN ||
          message.Get() == WBM_RIGHTBUTTONDOWN) {
        mi->SetFocus();
      }

      SendMessageToItem(message, mi);
    }

    return;
  }

  // handle messages aimed at the item in focus

  // top to bottom version : Widget* fi = GetRoot();
  // while (fi) {
  //   if (fi->MessageProc(message)) return;
  //   fi = fi->ChildInFocus;
  // }

  // bottom to top version:
  std::vector<WBGUID> message_path;
  for (Widget* target = GetFocusItem(); target; target = target->GetParent()) {
    message_path.push_back(target->GetGuid());
  }

  for (WBGUID guid : message_path) {
    Widget* item = ResolveItem(guid);
    if (!item || item->MarkedForDeletion()) continue;
    if (item->MessageProc(message)) return;
  }
}

Widget* Application::GetItemUnderMouse(const Point& Point, MessageType w) {
  if (!root_) {
    return nullptr;
  }
  Rect r = root_->GetScreenRect();
  return root_->GetItemUnderMouse(Point, r, w);
}

void Application::HandleResize() {
  WindowHandlerPlatform::HandleResize();

  if (draw_api_) {
    draw_api_->SetViewportSize(math::Size(x_res_, y_res_));
  }
  if (root_) {
    root_->SetPosition(Rect(0, 0, x_res_, y_res_));
  }
}

LRESULT Application::InjectMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) {
  return WindowProc(uMsg, wParam, lParam);
}

void Application::UpdateControlKeyStates() {
  QueryModifierKeyStates(alt_, ctrl_, shift_);
}

int32_t Application::GetKeyboardState() {
  return (alt_ * WB_KBSTATE_ALT) | (ctrl_ * WB_KBSTATE_CTRL) |
         (shift_ * WB_KBSTATE_SHIFT);
}

int32_t Application::GetInitialKeyboardDelay() {
  return GetKeyboardRepeatDelayMs();
}

int32_t Application::GetKeyboardRepeatTime() {
  return GetKeyboardRepeatIntervalMs();
}

namespace {

Point MousePosFromLParam(LPARAM lParam) {
  return Point(static_cast<int32_t>(static_cast<int16_t>(LOWORD(lParam))),
               static_cast<int32_t>(static_cast<int16_t>(HIWORD(lParam))));
}

}  // namespace

void Application::ReleaseOSMouseCapture() {
  struct ScopedFlag {
    bool& flag;
    bool prev;
    explicit ScopedFlag(bool& f) : flag(f), prev(f) { flag = true; }
    ~ScopedFlag() { flag = prev; }
  } guard(releasing_os_capture_);
  SetMouseCapture(false);
}

LRESULT Application::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam) {
  switch (uMsg) {
    case WM_ACTIVATE:
      if (LOWORD(wParam)) {
        UpdateControlKeyStates();
      } else {
        left_ = false;
        right_ = false;
        middle_ = false;
        click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_OFF;
        ReleaseCapture();
        ReleaseOSMouseCapture();
      }
      break;
    case WM_CANCELMODE:
      left_ = false;
      right_ = false;
      middle_ = false;
      click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_OFF;
      ReleaseCapture();
      ReleaseOSMouseCapture();
      break;
    case WM_CAPTURECHANGED:
      if (releasing_os_capture_) break;
      left_ = false;
      right_ = false;
      middle_ = false;
      click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_OFF;
      ReleaseCapture();
      break;
    case WM_MOUSEMOVE: {
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_MOUSEMOVE, 0, ap.x, ap.y));
    } break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
      left_ = true;

      SetMouseCapture(true);
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_LEFTBUTTONDOWN, 0, ap.x, ap.y));

      if (uMsg == WM_LBUTTONDBLCLK) {
        Send(Message(this, WBM_LEFTBUTTONDBLCLK, 0, ap.x, ap.y));
      }

      click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_LEFT;
      next_repeated_click_time_ =
          static_cast<int64_t>(global_timer.GetTime()) +
          static_cast<int64_t>(GetInitialKeyboardDelay());
    } break;
    case WM_LBUTTONUP: {
      left_ = false;
      if (!left_ && !right_ && !middle_) ReleaseOSMouseCapture();
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_LEFTBUTTONUP, 0, ap.x, ap.y));
      if (click_repeater_mode_ == MouseClickRepeatMode::WB_MCR_LEFT) {
        click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_OFF;
      }
    } break;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK: {
      right_ = true;
      SetMouseCapture(true);
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_RIGHTBUTTONDOWN, 0, ap.x, ap.y));

      if (uMsg == WM_RBUTTONDBLCLK) {
        Send(Message(this, WBM_RIGHTBUTTONDBLCLK, 0, ap.x, ap.y));
      }

      click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_RIGHT;
      next_repeated_click_time_ =
          static_cast<int64_t>(global_timer.GetTime()) +
          static_cast<int64_t>(GetInitialKeyboardDelay());
    } break;
    case WM_RBUTTONUP: {
      right_ = false;
      if (!left_ && !right_ && !middle_) ReleaseOSMouseCapture();
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_RIGHTBUTTONUP, 0, ap.x, ap.y));
      if (click_repeater_mode_ == MouseClickRepeatMode::WB_MCR_RIGHT) {
        click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_OFF;
      }
    } break;
    case WM_MBUTTONDOWN:
    case WM_MBUTTONDBLCLK: {
      middle_ = true;
      SetMouseCapture(true);
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_MIDDLEBUTTONDOWN, 0, ap.x, ap.y));

      if (uMsg == WM_MBUTTONDBLCLK) {
        Send(Message(this, WBM_MIDDLEBUTTONDBLCLK, 0, ap.x, ap.y));
      }

      click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_MIDDLE;
      next_repeated_click_time_ =
          static_cast<int64_t>(global_timer.GetTime()) +
          static_cast<int64_t>(GetInitialKeyboardDelay());
    } break;
    case WM_MBUTTONUP: {
      middle_ = false;
      if (!left_ && !right_ && !middle_) ReleaseOSMouseCapture();
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_MIDDLEBUTTONUP, 0, ap.x, ap.y));
      if (click_repeater_mode_ == MouseClickRepeatMode::WB_MCR_MIDDLE) {
        click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_OFF;
      }
    } break;
    case WM_MOUSEWHEEL: {
      Send(Message(this, WBM_MOUSEWHEEL, 0,
                   GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA));
    } break;
    case WM_SYSKEYDOWN:
    case WM_KEYDOWN:
      if (wParam == VK_CONTROL || wParam == VK_LCONTROL ||
          wParam == VK_RCONTROL) {
        ctrl_ = true;
      }
      if (wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT) {
        shift_ = true;
      }
      if (wParam == VK_MENU || wParam == VK_LMENU || wParam == VK_RMENU) {
        alt_ = true;
      }

      Send(Message(
          this, WBM_KEYDOWN, 0,
          Message::keyboard{static_cast<int32_t>(wParam), GetKeyboardState()}));
      break;
    case WM_SYSKEYUP:
    case WM_KEYUP:
      if (wParam == VK_CONTROL || wParam == VK_LCONTROL ||
          wParam == VK_RCONTROL) {
        ctrl_ = false;
      }
      if (wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT) {
        shift_ = false;
      }
      if (wParam == VK_MENU || wParam == VK_LMENU || wParam == VK_RMENU) {
        alt_ = false;
      }

      switch (wParam) {
        case VK_SNAPSHOT:
          screenshot_requested_ = true;
          break;
      }

      Send(Message(
          this, WBM_KEYUP, 0,
          Message::keyboard{static_cast<int32_t>(wParam), GetKeyboardState()}));
      break;
    case WM_SYSCHAR:
    case WM_CHAR:
      Send(Message(
          this, WBM_CHAR, 0,
          Message::keyboard{static_cast<int32_t>(wParam), GetKeyboardState()}));
      break;
    default:
      break;
  }

  return WindowHandlerPlatform::WindowProc(uMsg, wParam, lParam);
}

bool Application::Initialize() {
  atlas_ = std::make_unique<Atlas>(2048, 2048);
  if (!atlas_->InitializeTexture(device_.get())) {
    Log_Err("[gui] Error creating UI Texture Atlas");
    return false;
  }

  if (!draw_api_->Initialize(device_.get(), atlas_.get(),
                             math::Size(x_res_, y_res_)))
    return false;

  root_ = Root::Create(Rect(0, 0, x_res_, y_res_));
  root_->SetApplication(this);

  setlocale(LC_NUMERIC, "C");

  return true;
}

bool Application::Initialize(const renderer::WindowParameters& WindowParams) {
  if (!WindowHandlerPlatform::Initialize(WindowParams)) return false;
  return Initialize();
}

Widget* Application::GetRoot() { return root_.get(); }

Widget* Application::GetFocusItem() {
  if (Widget* focused = ResolveItem(focused_item_guid_)) {
    return focused;
  }
  return root_.get();
}

void Application::SetFocusedItem(Widget* item) {
  if (!item || item->MarkedForDeletion()) {
    focused_item_guid_ = 0;
    return;
  }
  focused_item_guid_ = item->GetGuid();
}

bool Application::HandleMessages() {
  // as this function is called once every frame, it's the best place to update
  // the timer as well
  global_timer.Update();

  // mouse click repeater
  if (click_repeater_mode_ != MouseClickRepeatMode::WB_MCR_OFF) {
    if (global_timer.GetTime() > next_repeated_click_time_) {
      Point ap = GetClientMousePos();

      switch (click_repeater_mode_) {
        case MouseClickRepeatMode::WB_MCR_LEFT:
          Send(Message(this, WBM_LEFTBUTTONREPEAT, 0, ap.x, ap.y));
          break;
        case MouseClickRepeatMode::WB_MCR_RIGHT:
          Send(Message(this, WBM_RIGHTBUTTONREPEAT, 0, ap.x, ap.y));
          break;
        case MouseClickRepeatMode::WB_MCR_MIDDLE:
          Send(Message(this, WBM_MIDDLEBUTTONREPEAT, 0, ap.x, ap.y));
          break;
        case MouseClickRepeatMode::WB_MCR_OFF:
          break;
      }
      next_repeated_click_time_ =
          static_cast<int64_t>(global_timer.GetTime()) +
          static_cast<int64_t>(GetKeyboardRepeatTime());
    }
  }

  if (!WindowHandlerPlatform::HandleMessages()) return false;

  // handle gui messages here
  ProcessPendingMessages();
  return true;
}

void Application::ProcessPendingMessages() {
  constexpr int kMaxMessagePasses = 16;
  for (int pass = 0; pass < kMaxMessagePasses; ++pass) {
    std::vector<Message> batch;
    {
      std::scoped_lock l(message_buffer_mutex_);
      if (message_buffer_.empty()) break;
      std::swap(batch, message_buffer_);
    }
    for (Message& msg : batch) {
      ProcessMessage(msg);
    }
  }
}

void Application::RegisterItem(Widget* Item) {
  if (!Item) return;
  items_[Item->GetGuid()] = Item;

  if (Item->GetScreenRect().Contains(mouse_pos_)) UpdateMouseItem();
}

void Application::UnRegisterItem(Widget* Item) {
  if (!Item) return;
  Widget* capture = GetMouseCaptureItem();
  if (capture && (capture == Item || capture->FindItemInParentTree(Item))) {
    mouse_capture_item_guid_ = 0;
  }

  Widget* current_mouse = GetMouseItem();
  const bool was_mouse_item =
      current_mouse &&
      (current_mouse == Item || current_mouse->FindItemInParentTree(Item));

  Widget* current_focus = ResolveItem(focused_item_guid_);
  const bool was_focused_item =
      current_focus &&
      (current_focus == Item || current_focus->FindItemInParentTree(Item));

  items_.erase(Item->GetGuid());

  if (was_focused_item) {
    Widget* surviving = Item->GetParent();
    if (surviving && ResolveItem(surviving->GetGuid()) != surviving) {
      surviving = nullptr;
    }
    focused_item_guid_ = surviving ? surviving->GetGuid() : 0;
  }

  if (was_mouse_item) {
    Widget* surviving = Item->GetParent();
    if (surviving && ResolveItem(surviving->GetGuid()) != surviving) {
      surviving = nullptr;
    }
    mouse_item_guid_ = surviving ? surviving->GetGuid() : 0;
  }

  // Read cached screen_rect_ directly rather than calling virtual
  // GetScreenRect(), as UnRegisterItem() is invoked from ~Widget().
  if (!destroying_ &&
      (was_mouse_item || Item->screen_rect_.Contains(mouse_pos_))) {
    UpdateMouseItem();
  }
}

void Application::UnRegisterSubtree(Widget* Item, Widget* surviving_parent) {
  if (!Item) return;

  if (!surviving_parent) {
    surviving_parent = Item->GetParent();
  }

  bool any_erased = false;
  bool was_mouse_item = false;
  bool was_focused_item = false;
  bool contained_mouse = false;

  auto unregister_node = [&](auto&& self, Widget* node) -> void {
    if (!node) return;
    Widget* capture = GetMouseCaptureItem();
    if (capture && (capture == node || capture->FindItemInParentTree(node))) {
      mouse_capture_item_guid_ = 0;
    }

    Widget* current_mouse = GetMouseItem();
    if (current_mouse &&
        (current_mouse == node || current_mouse->FindItemInParentTree(node))) {
      mouse_item_guid_ = 0;
      was_mouse_item = true;
    }

    Widget* current_focus = ResolveItem(focused_item_guid_);
    if (current_focus &&
        (current_focus == node || current_focus->FindItemInParentTree(node))) {
      focused_item_guid_ = 0;
      was_focused_item = true;
    }

    if (items_.erase(node->GetGuid()) > 0) {
      any_erased = true;
    }

    if (node->GetScreenRect().Contains(mouse_pos_)) {
      contained_mouse = true;
    }

    const uint32_t count = node->NumChildren();
    for (uint32_t i = 0; i < count; ++i) {
      self(self, node->GetChild(i));
    }
  };

  unregister_node(unregister_node, Item);

  if (was_mouse_item || was_focused_item) {
    if (surviving_parent &&
        ResolveItem(surviving_parent->GetGuid()) != surviving_parent) {
      surviving_parent = nullptr;
    }
    if (was_mouse_item) {
      mouse_item_guid_ = surviving_parent ? surviving_parent->GetGuid() : 0;
    }
    if (was_focused_item) {
      focused_item_guid_ = surviving_parent ? surviving_parent->GetGuid() : 0;
    }
  }

  if (!destroying_ && (was_mouse_item || (any_erased && contained_mouse))) {
    UpdateMouseItem();
  }
}

void Application::SetDone(bool d) { done_ = d; }

void Application::Display() { Display(draw_api_.get()); }

void Application::Display(DrawAPI* API) {
  CleanTrash();

  if (!API || !device_) return;

  FinalizeMouseCursor();
  SelectMouseCursor(renderer::MouseCursor::kArrow);

  API->SetViewportSize(math::Size(x_res_, y_res_));
  API->SetUIRenderState();
  device_->Clear(true, true, clear_color_);
  device_->BeginScene();

  if (atlas_) {
    atlas_->ClearImageUsageflags();
  }

  if (root_) {
    RenderWidgetTree(root_.get(), API);
  }

#ifndef _WIN32
  std::vector<Rect> input_rects;
  if (root_ && !root_->IsHidden()) {
    root_->CollectInputRects(root_->GetScreenRect(), input_rects,
                             /*include_self=*/false);
  }
  SetInputRegion(input_rects);
  const Widget* focus_item = GetFocusItem();
  const bool needs_keyboard = root_ && !root_->IsHidden() && focus_item &&
                              focus_item->NeedsKeyboardFocus();
  SetKeyboardInteractivity(needs_keyboard);
#endif

  API->FlushDrawBuffer();
  if (screenshot_requested_) {
    screenshot_requested_ = false;
    TakeScreenshot();
  }
  device_->EndScene();
  device_->Flip(vsync_);

  // Log_Dbg("End Frame");

  // this is a convenient place to store this:
  logger.ResetEntryCounter();

  // update frame time
  const int32_t frametime = global_timer.GetTime();
  RecordFrameTime(frametime - last_frame_time_);
  last_frame_time_ = frametime;
}

Widget* Application::FindItemByGuid(WBGUID Guid, const TCHAR* type) const {
  if (auto it = items_.find(Guid); it != items_.end()) {
    Widget* i = it->second;
    return (!type || i->InstanceOf(type)) ? i : nullptr;
  }
  return nullptr;
}

Widget* Application::ResolveItem(WBGUID guid) const {
  if (guid == 0) return nullptr;
  if (root_ && guid == root_->GetGuid()) return root_.get();
  return FindItemByGuid(guid);
}

void Application::Send(const Message& message) {
  std::scoped_lock l(message_buffer_mutex_);
  message_buffer_.emplace_back(message);
}

Widget* Application::SetCapture(Widget* Capturer) {
  Widget* old = GetMouseCaptureItem();
  if (Capturer && Capturer->MarkedForDeletion()) {
    return old;
  }
  mouse_capture_item_guid_ = Capturer ? Capturer->GetGuid() : 0;
  if (old && old != Capturer && !destroying_ && !old->MarkedForDeletion()) {
    old->OnCaptureLost();
  }
  return old;
}

bool Application::ReleaseCapture() {
  Widget* old = GetMouseCaptureItem();
  mouse_capture_item_guid_ = 0;
  if (old && !destroying_ && !old->MarkedForDeletion()) {
    old->OnCaptureLost();
  }
  return true;
}

void Application::UpdateMouseItem() {
  if (destroying_) return;
  if (updating_mouse_item_) {
    mouse_item_update_pending_ = true;
    return;
  }

  updating_mouse_item_ = true;
  struct UpdateMouseItemGuard {
    bool& active;
    ~UpdateMouseItemGuard() { active = false; }
  } guard{updating_mouse_item_};

  constexpr int kMaxMouseUpdatePasses = 16;
  for (int pass = 0; pass < kMaxMouseUpdatePasses; ++pass) {
    mouse_item_update_pending_ = false;
    if (destroying_) break;

    Widget* const mouse_item_old = GetMouseItem();
    Widget* const mouse_item_new = GetItemUnderMouse(mouse_pos_, WBM_MOUSEMOVE);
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
        if (destroying_) break;
        Widget* item = ResolveItem(guid);
        if (!item || item->MarkedForDeletion()) continue;
        item->OnMouseLeave();
      }

      for (WBGUID guid : enter_guids) {
        if (destroying_) break;
        Widget* item = ResolveItem(guid);
        if (!item || item->MarkedForDeletion()) continue;
        item->OnMouseEnter();
      }
    }

    if (!mouse_item_update_pending_) break;
  }
}

void Application::CleanTrash() {
  while (!trash_.empty()) {
    std::vector<std::unique_ptr<Widget>> local_trash;
    std::swap(local_trash, trash_);
    for (auto i = local_trash.size(); i > 0; --i) {
      local_trash[i - 1].reset();
    }
  }
}

Widget* Application::GetMouseItem() { return ResolveItem(mouse_item_guid_); }

Widget* Application::GetMouseCaptureItem() {
  return ResolveItem(mouse_capture_item_guid_);
}

bool Application::InitFont(std::string_view FontName, FontDescription* Font) {
  if (!Font) return false;

  auto f = std::make_unique<gui::Font>(atlas_.get());

  if (!f->Initialize(Font)) {
    return false;
  }

  std::string key(FontName);
  auto it = fonts_.find(key);
  const bool replacing_default =
      (it != fonts_.end() && it->second.get() == default_font_);

  if (!default_font_ || replacing_default) {
    default_font_ = f.get();
  }

  if (it != fonts_.end()) {
    it->second = std::move(f);
  } else {
    fonts_.emplace(std::move(key), std::move(f));
  }

  return true;
}

Font* Application::GetFont(std::string_view FontName) {
  auto f = fonts_.find(std::string(FontName));
  if (f != fonts_.end()) {
    return f->second.get();
  }
  Log_Warn("[gui] Font {:s} not found, falling back to default font", FontName);
  return default_font_;
}

Font* Application::GetDefaultFont() { return default_font_; }

bool Application::SetDefaultFont(std::string_view FontName) {
  auto it = fonts_.find(std::string(FontName));
  if (it == fonts_.end()) return false;
  default_font_ = it->second.get();
  return true;
}

void Application::AddToTrash(std::unique_ptr<Widget> item) {
  if (!item) return;
  item->MarkSubtreeForDeletion();
  UnRegisterSubtree(item.get());
  trash_.emplace_back(std::move(item));
}

bool Application::LoadXMLLayout(std::string_view XML) {
  auto doc = std::make_unique<xml::XMLDocument>();
  if (!doc->LoadFromString(XML)) {
    Log_Err("[gui] Error loading XML Layout: parsing failed");
    return false;
  }

  xml::XMLNode root = doc->GetDocumentNode();

  if (!root.GetChildCount("guidescriptor")) {
    Log_Err("[gui] Error loading XML Layout: 'guidescriptor' member missing");
    return false;
  }

  root = root.GetChild("guidescriptor");

  if (!root.GetChildCount("gui")) {
    Log_Err("[gui] Error loading XML Layout: 'gui' member missing");
    return false;
  }

  xml::XMLNode gui = root.GetChild("gui");
  if (!gui.HasAttribute("id")) {
    Log_Err("[gui] Error loading XML Layout: 'id' member missing from 'gui'");
    return false;
  }

  auto id = gui.GetAttribute("id");

  layout_repository_[id] = std::move(doc);

  return true;
}

bool Application::LoadXMLLayoutFromFile(std::string_view FileName) {
  auto content = base::ReadFileString(FileName);
  if (!content) {
    Log_Err("[gui] Error loading XML Layout: file '{:s}' not found", FileName);
    return false;
  }

  return LoadXMLLayout(*content);
}

bool Application::GenerateGUI(Widget* Root, std::string_view Layout) {
  if (!Root) return false;
  std::string l(Layout);
  if (layout_repository_.find(l) == layout_repository_.end()) {
    Log_Err("[gui] Error generating UI: layout '{:s}' not loaded", l);
    return false;
  }

  const bool b = GenerateGUIFromXML(Root, layout_repository_[l].get());
  if (!b) return false;

  style_manager_.ApplyStyles(Root);
  Message m = Root->BuildPositionMessage(Root->GetPosition(), true);
  Root->MessageProc(m);
  return true;
}

bool Application::GenerateGUITemplate(Widget* Root, std::string_view Layout,
                                      std::string_view TemplateID) {
  if (!Root) return false;
  std::string l(Layout);
  if (layout_repository_.find(l) == layout_repository_.end()) {
    Log_Err("[gui] Error generating UI template: layout '{:s}' not loaded", l);
    return false;
  }

  const bool b =
      GenerateGUITemplateFromXML(Root, layout_repository_[l].get(), TemplateID);
  if (!b) return false;

  style_manager_.ApplyStyles(Root);
  Message m = Root->BuildPositionMessage(Root->GetPosition(), true);
  Root->MessageProc(m);

  return true;
}

void Application::ApplyStyle(Widget* Target) {
  if (!Target) return;
  style_manager_.ApplyStyles(Target);
  Message m = Target->BuildPositionMessage(Target->GetPosition(), true);
  Target->MessageProc(m);
}

void Application::ReApplyStyle() {
  Widget* Root = GetRoot();
  if (!Root) return;
  style_manager_.ApplyStyles(Root);
  Message m = Root->BuildPositionMessage(Root->GetPosition(), true);
  Root->MessageProc(m);
}

bool Application::LoadCSS(std::string_view CSS, bool ResetStyleManager) {
  if (ResetStyleManager) style_manager_.Reset();
  return style_manager_.ParseStyleData(CSS);
}

bool Application::LoadCSSFromFile(std::string_view FileName,
                                  bool ResetStyleManager) {
  auto content = base::ReadFileString(FileName);
  if (!content) {
    Log_Err("[gui] Error loading CSS: file '{:s}' not found", FileName);
    return false;
  }

  return LoadCSS(*content, ResetStyleManager);
}

Atlas* Application::GetAtlas() { return atlas_.get(); }

Skin* Application::GetSkin() { return skin_.get(); }

bool Application::LoadSkin(std::string_view XML,
                           std::vector<int>& enabledGlyphs) {
  if (!atlas_ || !skin_) return false;
  xml::XMLDocument doc;
  if (!doc.LoadFromString(XML)) return false;
  if (!doc.GetDocumentNode().GetChildCount("whiteboardskin")) return false;

  xml::XMLNode r = doc.GetDocumentNode().GetChild("whiteboardskin");

  for (int32_t x = 0; x < r.GetChildCount("image"); x++) {
    xml::XMLNode n = r.GetChild("image", x);
    auto img = n.GetAttributeAsString("image");

    auto data = B64Decode(img);

    std::unique_ptr<uint8_t[]> Image;
    int32_t XRes = 0, YRes = 0;
    if (DecompressPNG((unsigned char*)data.c_str(), data.size(), &Image, &XRes,
                      &YRes)) {
      ARGBtoABGR(Image.get(), XRes, YRes);
      ClearZeroAlpha(Image.get(), XRes, YRes);

      for (int32_t y = 0; y < n.GetChildCount("element"); y++) {
        xml::XMLNode e = n.GetChild("element", y);

        Rect r2;
        e.GetAttributeAsInteger("x1", &r2.x1);
        e.GetAttributeAsInteger("y1", &r2.y1);
        e.GetAttributeAsInteger("x2", &r2.x2);
        e.GetAttributeAsInteger("y2", &r2.y2);

        Point b;
        e.GetAttributeAsInteger("x-behavior", &b.x);
        e.GetAttributeAsInteger("y-behavior", &b.y);

        const AtlasHandle h = atlas_->AddImage(Image.get(), XRes, YRes, r2);
        skin_->AddElement(e.GetAttributeAsString("name"), h,
                          static_cast<SkinElementBehavior>(b.x),
                          static_cast<SkinElementBehavior>(b.y));
      }
    }
  }

  for (int32_t x = 0; x < r.GetChildCount("mosaic"); x++) {
    xml::XMLNode m = r.GetChild("mosaic", x);

    Rect r2;
    m.GetAttributeAsInteger("overshootx1", &r2.x1);
    m.GetAttributeAsInteger("overshooty1", &r2.y1);
    m.GetAttributeAsInteger("overshootx2", &r2.x2);
    m.GetAttributeAsInteger("overshooty2", &r2.y2);

    skin_->AddMosaic(m.GetAttributeAsString("name"),
                     m.GetAttributeAsString("description"), r2.x1, r2.y1, r2.x2,
                     r2.y2);
  }

  for (int32_t x = 0; x < r.GetChildCount("font"); x++) {
    xml::XMLNode n = r.GetChild("font", x);

    auto Name = n.GetAttributeAsString("name");

    auto img = n.GetAttributeAsString("image");
    auto bin = n.GetAttributeAsString("binary");

    const int32_t Sizeimg = 0;
    const int32_t Sizebin = 0;
    auto dataimg = B64Decode(img);
    auto databin = B64Decode(bin);

    int32_t XRes = 0, YRes = 0;
    std::unique_ptr<uint8_t[]> Image;
    if (DecompressPNG((unsigned char*)dataimg.c_str(), dataimg.size(), &Image,
                      &XRes, &YRes)) {
      ARGBtoABGR(Image.get(), XRes, YRes);
      auto fd = std::make_unique<FontDescription>();
      if (fd->LoadBMFontBinary((unsigned char*)databin.c_str(), databin.size(),
                               Image.get(), XRes, YRes, &enabledGlyphs)) {
        InitFont(Name, fd.get());
      } else if (fd->LoadBMFontText((unsigned char*)databin.c_str(),
                                    databin.size(), Image.get(), XRes, YRes,
                                    &enabledGlyphs)) {
        InitFont(Name, fd.get());
      }

      fd.reset();
    }
  }

  return true;
}

bool Application::LoadSkinFromFile(std::string_view FileName,
                                   std::vector<int>& enabledGlyphs) {
  auto content = base::ReadFileString(FileName);
  if (!content) {
    Log_Err("[gui] Error loading Skin: file '{:s}' not found", FileName);
    return false;
  }

  const bool b = LoadSkin(*content, enabledGlyphs);
  if (b) Log_Nfo("[gui] Successfully loaded Skin '{:s}'", FileName);

  return b;
}

bool Application::GenerateGUIFromXML(Widget* Root, xml::XMLDocument* doc) {
  xml::XMLNode root = doc->GetDocumentNode();

  if (!root.GetChildCount("guidescriptor")) return false;

  root = root.GetChild("guidescriptor");

  if (!root.GetChildCount("gui")) return false;

  xml::XMLNode gui = root.GetChild("gui");

  return ProcessGUIXML(Root, gui);
}

bool Application::GenerateGUITemplateFromXML(Widget* Root, xml::XMLDocument* doc,
                                             std::string_view TemplateID) {
  xml::XMLNode root = doc->GetDocumentNode();

  if (!root.GetChildCount("guidescriptor")) return false;

  root = root.GetChild("guidescriptor");

  for (int32_t x = 0; x < root.GetChildCount("guitemplate"); x++) {
    xml::XMLNode t = root.GetChild("guitemplate", x);

    if (t.HasAttribute("id")) {
      if (t.GetAttributeAsString("id") == TemplateID) {
        if (t.HasAttribute("class")) {
          auto a = Split(t.GetAttribute("class"), " ");
          for (const auto& s : a) {
            if (!s.empty()) Root->AddClass(s);
          }
        }

        return ProcessGUIXML(Root, t);
      }
    }
  }

  return false;
}

bool Application::ProcessGUIXML(Widget* Root, const xml::XMLNode& node) {
  Rect Pos(5, 5, 25, 25);

  bool b = true;
  for (int i = 0; i < node.GetChildCount(); i++) {
    b &= GenerateGUIFromXMLNode(Root, node.GetChild(i), &Pos);
    Pos =
        Rect(Pos.BottomLeft() + Point(0, 2), Pos.BottomLeft() + Point(20, 22));
  }
  return b;
}

bool Application::GenerateGUIFromXMLNode(Widget* Root, const xml::XMLNode& node,
                                         Rect* Pos) {
  Rect item_pos = *Pos;

  if (node.HasAttribute("pos")) {
    const auto& pos = node.GetAttribute("pos");
    if (std::count(pos.begin(), pos.end(), ',') == 3) {
      int32_t x1 = 0, y1 = 0, x2 = 0, y2 = 0;
      if (std::sscanf(pos.c_str(), "%d,%d,%d,%d", &x1, &y1, &x2, &y2) == 4) {
        item_pos.x1 = x1;
        item_pos.y1 = y1;
        item_pos.x2 = x2;
        item_pos.y2 = y2;
      }
    } else {
      int32_t x = 0, y = 0;
      if (std::sscanf(pos.c_str(), "%d,%d", &x, &y) == 2) {
        item_pos.MoveTo(x, y);
      }
    }
  }

  if (node.HasAttribute("size")) {
    int32_t x = 0, y = 0;
    if (std::sscanf(node.GetAttribute("size").c_str(), "%d,%d", &x, &y) == 2) {
      item_pos.SetSize(x, y);
    }
  }

  Widget* NewItem = GenerateUIItem(Root, node, item_pos);
  if (!NewItem) return false;
  *Pos = item_pos;

  if (node.HasAttribute("id")) NewItem->SetID(node.GetAttribute("id"));

  if (node.HasAttribute("class")) {
    auto a = Split(node.GetAttribute("class"), " ");
    for (const auto& s : a) {
      if (!s.empty()) NewItem->AddClass(s);
    }
  }

  return ProcessGUIXML(NewItem, node);
}

Widget* Application::GenerateUIItem(Widget* Root, const xml::XMLNode& node,
                                    const Rect& Pos) {
  const std::string tag_name = node.GetNodeName();
  const auto it = factory_callbacks_.find(tag_name);
  if (it != factory_callbacks_.end() && it->second) {
    return it->second(Root, node, Pos);
  }

  Log_Err("[xml2gui] Unknown tag: '{:s}'", tag_name);
  return nullptr;
}

void Application::RegisterUIFactoryCallback(std::string_view ElementName,
                                            FactoryCallback FactoryCallback) {
  const std::string key(ElementName);
  if (!FactoryCallback) {
    factory_callbacks_.erase(key);
    return;
  }
  factory_callbacks_[key] = FactoryCallback;
}

int32_t Application::ParseScreenshotIndex(std::string_view file_name,
                                          std::string_view prefix) {
  if (!file_name.starts_with(prefix)) return -1;
  std::string_view rest = file_name.substr(prefix.size());
  if (!rest.starts_with('_')) return -1;
  rest.remove_prefix(1);

  int32_t index = -1;
  const auto [ptr, ec] =
      std::from_chars(rest.data(), rest.data() + rest.size(), index);
  if (ec != std::errc{} || index < 0) return -1;
  return index;
}

void Application::TakeScreenshot() {
  if (!draw_api_ || !draw_api_->GetDevice()) return;

  std::error_code ec;
  std::filesystem::create_directory("Screenshots", ec);

  int32_t maxcnt = 0;
  {
    auto s = screen_shot_name_ + "_*.png";
    FileList fl(s, "Screenshots");

    for (auto& File : fl.Files) {
      const int32_t no = ParseScreenshotIndex(File.FileName, screen_shot_name_);
      maxcnt = std::max(maxcnt, no);
    }
  }

  draw_api_->FlushDrawBuffer();

  auto b = draw_api_->GetDevice()->CreateBlendState();
  if (!b) return;
  b->SetBlendEnable(0, true);
  b->SetIndependentBlend(true);
  b->SetSrcBlend(0, renderer::BlendFactor::kZero);
  b->SetDestBlend(0, renderer::BlendFactor::kOne);
  b->SetSrcBlendAlpha(0, renderer::BlendFactor::kOne);
  b->SetDestBlendAlpha(0, renderer::BlendFactor::kZero);
  draw_api_->GetDevice()->SetRenderState(b.get());

  {
    ScopedDrawState draw_state_guard(draw_api_.get());
    const Rect full_rect(0, 0, x_res_, y_res_);
    draw_api_->SetParentCropRect(full_rect);
    draw_api_->SetCropRect(full_rect);
    draw_api_->SetOffset(Point(0, 0));
    draw_api_->SetOpacity(255);
    draw_api_->DrawRect(full_rect, Color{0xff000000});
    draw_api_->FlushDrawBuffer();
  }

  auto fname = std::format("Screenshots/{:s}_{:04d}.png", screen_shot_name_,
                           maxcnt + 1);
  draw_api_->GetDevice()->TakeScreenShot(fname);

  draw_api_->SetUIRenderState();
}

void Application::RecordFrameTime(int32_t frame_time_ms) {
  frame_times_.Add(frame_time_ms);
}

float Application::GetFrameRate() {
  const int32_t frame_count = std::min<int32_t>(frame_times_.NumItems(), 60);
  if (frame_count <= 0) return 0.0f;

  int32_t frame_time_acc = 0;
  for (int32_t x = 0; x < frame_count; ++x) {
    frame_time_acc += frame_times_[x];
  }

  if (frame_time_acc <= 0) return 9999.0f;
  return 1000.0f /
         (static_cast<float>(frame_time_acc) / static_cast<float>(frame_count));
}

}  // namespace gui
