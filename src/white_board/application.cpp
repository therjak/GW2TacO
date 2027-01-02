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
#include <span>
#include <string>
#include <string_view>
#include <system_error>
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

module whiteboard;

import :application;
import :gui_item;
import file_io;
import math;

using math::Point;
using math::Rect;
using renderer::WindowHandlerPlatform;

namespace gui {

Application::Application()
    : WindowHandlerPlatform(),
      draw_api_(std::make_unique<DrawAPI>()),
      last_frame_time_(0),
      vsync_(true) {
  mouse_pos_ = Point(-1, -1);

  // initialize default factory calls
  layout_builder_.RegisterDefaultFactories();
}

Application::~Application() {
  destroying_ = true;
  input_router_.Reset();
  registry_.Clear();
  resources_.Clear();
  draw_api_.reset();
  layout_builder_.Clear();
}

bool Application::SendMessageToItem(const Message& message, Widget* Target) {
  if (Root* root = registry_.GetRoot();
      root && message.GetTarget() == root->GetGuid()) {
    Target = root;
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
      if (msg_pos != mouse_pos_ || message.Get() == WBM_MOUSEMOVE ||
          hover_dirty_) {
        mouse_pos_ = msg_pos;
        hover_dirty_ = false;
        UpdateMouseItem();
      }
    } else if (hover_dirty_) {
      hover_dirty_ = false;
      UpdateMouseItem();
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
        input_router_.SetMouseCaptureGuid(0);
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
  Root* root = registry_.GetRoot();
  if (!root) {
    return nullptr;
  }
  if (root->IsLayoutDirty()) {
    LayoutWidgetTree(root);
  }
  Rect r = root->GetScreenRect();
  return root->GetItemUnderMouse(Point, r, w);
}

void Application::HandleResize() {
  WindowHandlerPlatform::HandleResize();

  if (draw_api_) {
    draw_api_->SetViewportSize(math::Size(x_res_, y_res_));
  }
  if (Root* root = registry_.GetRoot()) {
    root->SetPosition(Rect(0, 0, x_res_, y_res_));
    root->MarkLayoutDirty();
  }
}

LRESULT Application::InjectMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) {
  return WindowProc(uMsg, wParam, lParam);
}

void Application::UpdateControlKeyStates() {
  bool alt = false;
  bool ctrl = false;
  bool shift = false;
  QueryModifierKeyStates(alt, ctrl, shift);
  input_router_.SetModifierStates(alt, ctrl, shift);
}

int32_t Application::GetKeyboardState() const {
  return input_router_.GetKeyboardState();
}

int32_t Application::GetInitialKeyboardDelay() const {
  return GetKeyboardRepeatDelayMs();
}

int32_t Application::GetKeyboardRepeatTime() const {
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
    InputRouter& router;
    bool prev;
    explicit ScopedFlag(InputRouter& r)
        : router(r), prev(r.IsReleasingOSCapture()) {
      router.SetReleasingOSCapture(true);
    }
    ~ScopedFlag() { router.SetReleasingOSCapture(prev); }
  } guard(input_router_);
  SetMouseCapture(false);
}

LRESULT Application::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam) {
  switch (uMsg) {
    case WM_ACTIVATE:
      if (LOWORD(wParam)) {
        UpdateControlKeyStates();
      } else {
        input_router_.OnCancelInput(*this, destroying_,
                                    /*release_os_capture=*/true);
      }
      break;
    case WM_CANCELMODE:
      input_router_.OnCancelInput(*this, destroying_,
                                  /*release_os_capture=*/true);
      break;
    case WM_CAPTURECHANGED:
      if (input_router_.IsReleasingOSCapture()) break;
      input_router_.OnCancelInput(*this, destroying_,
                                  /*release_os_capture=*/false);
      break;
    case WM_MOUSEMOVE: {
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_MOUSEMOVE, 0, ap.x, ap.y));
    } break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
      SetMouseCapture(true);
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_LEFTBUTTONDOWN, 0, ap.x, ap.y));
      if (uMsg == WM_LBUTTONDBLCLK) {
        Send(Message(this, WBM_LEFTBUTTONDBLCLK, 0, ap.x, ap.y));
      }
      input_router_.OnMouseButtonDown(
          MouseClickRepeatMode::WB_MCR_LEFT,
          static_cast<int64_t>(global_timer.GetTime()),
          GetInitialKeyboardDelay());
    } break;
    case WM_LBUTTONUP: {
      if (input_router_.OnMouseButtonUp(MouseClickRepeatMode::WB_MCR_LEFT)) {
        ReleaseOSMouseCapture();
      }
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_LEFTBUTTONUP, 0, ap.x, ap.y));
    } break;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK: {
      SetMouseCapture(true);
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_RIGHTBUTTONDOWN, 0, ap.x, ap.y));
      if (uMsg == WM_RBUTTONDBLCLK) {
        Send(Message(this, WBM_RIGHTBUTTONDBLCLK, 0, ap.x, ap.y));
      }
      input_router_.OnMouseButtonDown(
          MouseClickRepeatMode::WB_MCR_RIGHT,
          static_cast<int64_t>(global_timer.GetTime()),
          GetInitialKeyboardDelay());
    } break;
    case WM_RBUTTONUP: {
      if (input_router_.OnMouseButtonUp(MouseClickRepeatMode::WB_MCR_RIGHT)) {
        ReleaseOSMouseCapture();
      }
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_RIGHTBUTTONUP, 0, ap.x, ap.y));
    } break;
    case WM_MBUTTONDOWN:
    case WM_MBUTTONDBLCLK: {
      SetMouseCapture(true);
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_MIDDLEBUTTONDOWN, 0, ap.x, ap.y));
      if (uMsg == WM_MBUTTONDBLCLK) {
        Send(Message(this, WBM_MIDDLEBUTTONDBLCLK, 0, ap.x, ap.y));
      }
      input_router_.OnMouseButtonDown(
          MouseClickRepeatMode::WB_MCR_MIDDLE,
          static_cast<int64_t>(global_timer.GetTime()),
          GetInitialKeyboardDelay());
    } break;
    case WM_MBUTTONUP: {
      if (input_router_.OnMouseButtonUp(MouseClickRepeatMode::WB_MCR_MIDDLE)) {
        ReleaseOSMouseCapture();
      }
      const Point ap = MousePosFromLParam(lParam);
      Send(Message(this, WBM_MIDDLEBUTTONUP, 0, ap.x, ap.y));
    } break;
    case WM_MOUSEWHEEL: {
      Send(Message(this, WBM_MOUSEWHEEL, 0,
                   GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA));
    } break;
    case WM_SYSKEYDOWN:
    case WM_KEYDOWN:
      if (wParam == VK_CONTROL || wParam == VK_LCONTROL ||
          wParam == VK_RCONTROL) {
        input_router_.SetCtrl(true);
      }
      if (wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT) {
        input_router_.SetShift(true);
      }
      if (wParam == VK_MENU || wParam == VK_LMENU || wParam == VK_RMENU) {
        input_router_.SetAlt(true);
      }

      Send(Message(
          this, WBM_KEYDOWN, 0,
          Message::keyboard{static_cast<int32_t>(wParam), GetKeyboardState()}));
      break;
    case WM_SYSKEYUP:
    case WM_KEYUP:
      if (wParam == VK_CONTROL || wParam == VK_LCONTROL ||
          wParam == VK_RCONTROL) {
        input_router_.SetCtrl(false);
      }
      if (wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT) {
        input_router_.SetShift(false);
      }
      if (wParam == VK_MENU || wParam == VK_LMENU || wParam == VK_RMENU) {
        input_router_.SetAlt(false);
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
  if (!resources_.InitializeAtlas(device_.get())) {
    return false;
  }

  if (!draw_api_->Initialize(device_.get(), resources_.GetAtlas(),
                             math::Size(x_res_, y_res_)))
    return false;

  registry_.SetRoot(Root::Create(Rect(0, 0, x_res_, y_res_)), this);

  setlocale(LC_NUMERIC, "C");

  return true;
}

bool Application::Initialize(const renderer::WindowParameters& WindowParams) {
  if (!WindowHandlerPlatform::Initialize(WindowParams)) return false;
  return Initialize();
}

Widget* Application::GetRoot() const { return registry_.GetRoot(); }

Widget* Application::GetFocusItem() const {
  if (Widget* focused = ResolveItem(input_router_.GetFocusedItemGuid())) {
    return focused;
  }
  return registry_.GetRoot();
}

void Application::SetFocusedItem(Widget* item) {
  if (!item || item->MarkedForDeletion()) {
    input_router_.SetFocusedItemGuid(0);
    return;
  }
  input_router_.SetFocusedItemGuid(item->GetGuid());
}

void Application::PollInputRepeat() {
  global_timer.Update();

  const MessageType repeat_msg = input_router_.PollClickRepeat(
      static_cast<int64_t>(global_timer.GetTime()), GetKeyboardRepeatTime());
  if (repeat_msg != WBM_NONE) {
    const Point ap = GetClientMousePos();
    Send(Message(this, repeat_msg, 0, ap.x, ap.y));
  }
}

bool Application::HandleMessages() {
  // Phase 1: Update timer and enqueue any due click-repeat message.
  PollInputRepeat();

  // Phase 2: Drain OS events into the message queue.
  if (!WindowHandlerPlatform::HandleMessages()) return false;

  // Phase 3: Dispatch queued messages and reconcile deferred hover state.
  ProcessPendingMessages();

  // Phase 4: Sweep widgets marked for deletion.
  CleanTrash();
  return true;
}

void Application::RequestHoverUpdate() {
  if (destroying_) return;
  if (dispatch_depth_ > 0) {
    hover_dirty_ = true;
    return;
  }
  hover_dirty_ = false;
  UpdateMouseItem();
}

void Application::ProcessPendingMessages() {
  struct DispatchDepthGuard {
    int32_t& depth;
    explicit DispatchDepthGuard(int32_t& d) : depth(d) { ++depth; }
    ~DispatchDepthGuard() { --depth; }
  };

  {
    DispatchDepthGuard guard(dispatch_depth_);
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

  if (dispatch_depth_ == 0 && !destroying_) {
    if (Root* root = registry_.GetRoot(); root && root->IsLayoutDirty()) {
      LayoutWidgetTree(root);
    }
    if (hover_dirty_) {
      hover_dirty_ = false;
      UpdateMouseItem();
    }
  }
}

void Application::RegisterItem(Widget* Item) {
  if (registry_.RegisterItem(Item, mouse_pos_)) {
    RequestHoverUpdate();
  }
}

void Application::UnRegisterItem(Widget* Item) {
  if (registry_.UnRegisterItem(Item, &input_router_, mouse_pos_) &&
      !destroying_) {
    RequestHoverUpdate();
  }
}

void Application::UnRegisterSubtree(Widget* Item, Widget* surviving_parent) {
  if (registry_.UnRegisterSubtree(Item, surviving_parent, &input_router_,
                                  mouse_pos_) &&
      !destroying_) {
    RequestHoverUpdate();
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

  if (Atlas* atlas = resources_.GetAtlas()) {
    atlas->ClearImageUsageflags();
  }

  Root* root = registry_.GetRoot();
  if (root) {
    LayoutWidgetTree(root);
    RenderWidgetTree(root, API);
  }

#ifndef _WIN32
  std::vector<Rect> input_rects;
  if (root && !root->IsHidden()) {
    root->CollectInputRects(root->GetScreenRect(), input_rects,
                            /*include_self=*/false);
  }
  SetInputRegion(input_rects);
  const Widget* focus_item = GetFocusItem();
  const bool needs_keyboard = root && !root->IsHidden() && focus_item &&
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
  return registry_.FindItemByGuid(Guid, type);
}

Widget* Application::ResolveItem(WBGUID guid) const {
  return registry_.ResolveItem(guid);
}

void Application::Send(const Message& message) {
  std::scoped_lock l(message_buffer_mutex_);
  message_buffer_.emplace_back(message);
}

Widget* Application::SetCapture(Widget* Capturer) {
  return input_router_.SetCapture(*this, Capturer, destroying_);
}

bool Application::ReleaseCapture() {
  return input_router_.ReleaseCapture(*this, destroying_);
}

void Application::UpdateMouseItem() {
  input_router_.UpdateHover(*this, mouse_pos_, destroying_);
}

void Application::CleanTrash() { registry_.CleanTrash(); }

Widget* Application::GetMouseItem() const {
  return ResolveItem(input_router_.GetMouseItemGuid());
}

Widget* Application::GetMouseCaptureItem() const {
  return ResolveItem(input_router_.GetMouseCaptureGuid());
}

bool Application::InitFont(std::string_view FontName, FontDescription* Font) {
  return resources_.InitFont(FontName, Font);
}

Font* Application::GetFont(std::string_view FontName) const {
  return resources_.GetFont(FontName);
}

Font* Application::GetDefaultFont() const {
  return resources_.GetDefaultFont();
}

bool Application::SetDefaultFont(std::string_view FontName) {
  return resources_.SetDefaultFont(FontName);
}

void Application::AddToTrash(std::unique_ptr<Widget> item) {
  if (registry_.AddToTrash(std::move(item), &input_router_, mouse_pos_) &&
      !destroying_) {
    RequestHoverUpdate();
  }
}

bool Application::LoadXMLLayout(std::string_view XML) {
  return layout_builder_.LoadXMLLayout(XML);
}

bool Application::LoadXMLLayoutFromFile(std::string_view FileName) {
  return layout_builder_.LoadXMLLayoutFromFile(FileName);
}

bool Application::GenerateGUI(Widget* Root, std::string_view Layout) {
  if (!layout_builder_.GenerateGUI(Root, Layout)) return false;
  ApplyStyle(Root);
  return true;
}

bool Application::GenerateGUITemplate(Widget* Root, std::string_view Layout,
                                      std::string_view TemplateID) {
  if (!layout_builder_.GenerateGUITemplate(Root, Layout, TemplateID)) {
    return false;
  }
  ApplyStyle(Root);
  return true;
}

void Application::ApplyStyle(Widget* Target) {
  if (!Target) return;
  style_manager_.ApplyStyles(Target);
  Message m = Target->BuildPositionMessage(Target->GetPosition(), true);
  Target->MessageProc(m);
}

void Application::ReApplyStyle() { ApplyStyle(GetRoot()); }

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

Atlas* Application::GetAtlas() const { return resources_.GetAtlas(); }

Skin* Application::GetSkin() const { return resources_.GetSkin(); }

bool Application::LoadSkin(std::string_view XML,
                           std::span<const int> enabled_glyphs) {
  return resources_.LoadSkin(XML, enabled_glyphs);
}

bool Application::LoadSkinFromFile(std::string_view FileName,
                                   std::span<const int> enabled_glyphs) {
  return resources_.LoadSkinFromFile(FileName, enabled_glyphs);
}

void Application::RegisterUIFactoryCallback(std::string_view ElementName,
                                            FactoryCallback FactoryCallback) {
  layout_builder_.RegisterFactoryCallback(ElementName, FactoryCallback);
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

float Application::GetFrameRate() const {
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
