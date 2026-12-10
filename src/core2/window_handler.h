#pragma once

#ifdef _WIN32
#include <windows.h>
#else
#include "src/base/win_compat.h"
#endif

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "src/core2/enums.h"

import math;
import renderer;

namespace renderer {

class Device;

//////////////////////////////////////////////////////////////////////////
// window init parameter structure

class WindowParameters {
 public:
  WindowParameters();
  WindowParameters(void* h_instance, bool full_screen, int32_t x_res,
                   int32_t y_res, const char* window_title,
                   void* icon = nullptr, bool maximized = false,
                   bool resize_disabled = false);

  [[nodiscard]] std::unique_ptr<Device> CreateDevice() const;

  void* h_instance_ = nullptr;
  bool full_screen_ = false;
  int32_t x_res_ = 800;
  int32_t y_res_ = 600;
  const char* window_title_ = nullptr;
  void* icon_ = nullptr;
  bool maximized_ = false;
  bool resize_disabled_ = false;
  DeviceApi api_ = DeviceApi::kDx11;

  uint32_t override_window_style_ = 0;
  uint32_t override_window_style_ex_ = 0;
};

//////////////////////////////////////////////////////////////////////////
// interface

class WindowHandler {
 public:
  WindowHandler();
  virtual ~WindowHandler();

  // this initializer will change to accommodate multiple platforms at once once
  // we get to that point:
  virtual bool Initialize(const WindowParameters& window_params) = 0;

  virtual void Destroy();
  virtual bool HandleMessages() = 0;
  virtual bool HandleOSMessages() = 0;
  virtual bool DeviceOk() = 0;
  virtual void ToggleFullScreen() = 0;

  virtual void* GetNativeHandle() { return nullptr; }

  virtual int32_t GetXRes();
  virtual int32_t GetYRes();
  virtual WindowParameters* GetInitParameters();

  virtual void SelectMouseCursor(MouseCursor cursor);
  virtual void FinalizeMouseCursor() = 0;
  math::Point GetMousePos();
  math::Point GetLeftDownPos();
  math::Point GetRightDownPos();
  math::Point GetMidDownPos();

  Device* GetDevice() { return device_.get(); }

  virtual void SetWindowTitle(std::string_view title) = 0;
  virtual void SetInactiveFrameLimiter(bool set);

  virtual void* GetWaylandDisplay() { return nullptr; }
  virtual void* GetWaylandSurface() { return nullptr; }
  virtual void SetKeyboardInteractivity(bool /*interactive*/) {}
  virtual bool GetClipboardText(std::string& /*out_text*/) { return false; }
  virtual bool SetClipboardText(std::string_view /*text*/) { return false; }
  virtual void SetMouseCapture(bool /*capture*/) {}
  virtual math::Point ScreenToClientPoint(math::Point pt) const { return pt; }
  virtual math::Point GetClientMousePos() const { return mouse_pos_; }
  virtual void QueryModifierKeyStates(bool& /*alt*/, bool& /*ctrl*/,
                                      bool& /*shift*/) const {}
  virtual int32_t GetKeyboardRepeatDelayMs() const { return 500; }
  virtual int32_t GetKeyboardRepeatIntervalMs() const { return 28; }
  virtual bool IsRightMouseButtonDown() const { return false; }
  virtual void OpenUrl(std::string_view /*url*/) {}
  virtual std::string OpenFileDialog(std::string_view /*title*/,
                                     std::string_view /*filter_name*/,
                                     std::string_view /*filter_pattern*/) {
    return {};
  }
  virtual std::string SaveFileDialog(std::string_view /*title*/,
                                     std::string_view /*filter_name*/,
                                     std::string_view /*filter_pattern*/,
                                     std::string_view /*default_ext*/) {
    return {};
  }

 protected:
  virtual void HandleResize() = 0;
  virtual void HandleAltEnter() = 0;

  bool done_ = false;
  std::unique_ptr<Device> device_;
  bool active_ = false;
  bool maximized_ = false;
  bool minimized_ = false;
  math::Rect client_rect_;

  bool inactive_frame_limiter_ = true;
  int32_t limited_fps_ = 20;
  int32_t last_rendered_frame_ = 0;

  int32_t x_res_ = 0, y_res_ = 0;

  WindowParameters init_parameters_;

  MouseCursor current_mouse_cursor_ = MouseCursor::kArrow;

  math::Point mouse_pos_, left_down_pos_, right_down_pos_, mid_down_pos_;
};

//////////////////////////////////////////////////////////////////////////
// platform implementation

#ifdef _WIN32
class WindowHandlerWin : public WindowHandler {
 public:
  WindowHandlerWin();
  ~WindowHandlerWin() override;

  bool Initialize(const WindowParameters& window_params) override;
  void Destroy() override;
  bool HandleMessages() override;
  bool HandleOSMessages() override;
  bool DeviceOk() override;
  void ToggleFullScreen() override;

  void* GetNativeHandle() override { return window_handle_; }
  HWND GetHandle();

  void FinalizeMouseCursor() override;
  void SetWindowTitle(std::string_view title) override;
  bool GetClipboardText(std::string& out_text) override;
  bool SetClipboardText(std::string_view text) override;
  void SetMouseCapture(bool capture) override;
  math::Point ScreenToClientPoint(math::Point pt) const override;
  math::Point GetClientMousePos() const override;
  void QueryModifierKeyStates(bool& alt, bool& ctrl,
                              bool& shift) const override;
  int32_t GetKeyboardRepeatDelayMs() const override;
  int32_t GetKeyboardRepeatIntervalMs() const override;
  bool IsRightMouseButtonDown() const override;
  void OpenUrl(std::string_view url) override;
  std::string OpenFileDialog(std::string_view title,
                             std::string_view filter_name,
                             std::string_view filter_pattern) override;
  std::string SaveFileDialog(std::string_view title,
                             std::string_view filter_name,
                             std::string_view filter_pattern,
                             std::string_view default_ext) override;

 protected:
  static LRESULT CALLBACK WndProcProxy(HWND h_wnd, UINT u_msg, WPARAM w_param,
                                       LPARAM l_param);
  virtual LRESULT WindowProc(UINT u_msg, WPARAM w_param, LPARAM l_param);

  void HandleResize() override;
  void HandleAltEnter() override;

  HWND window_handle_ = nullptr;
  WINDOWPLACEMENT window_placement_{};
  int32_t dw_style_ = 0;
  int32_t full_screen_x_ = 0, full_screen_y_ = 0;

 private:
  HCURSOR& MouseCursorsAt(MouseCursor c) {
    return mouse_cursors_[static_cast<uint16_t>(c)];
  }

  std::array<HCURSOR, 8> mouse_cursors_ = {0};
};

using WindowHandlerPlatform = WindowHandlerWin;
#else
class WindowHandlerWayland;
using WindowHandlerPlatform = WindowHandlerWayland;
}  // namespace renderer
#include "src/core2/window_handler_wayland.h"
namespace renderer {
#endif

}  // namespace renderer
