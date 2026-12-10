#pragma once

#include <wayland-client.h>
#include <wayland-cursor.h>
#include <xkbcommon/xkbcommon.h>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "src/base/win_compat.h"
#include "src/core2/enums.h"
#include "src/core2/window_handler.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

namespace renderer {

class WindowHandlerWayland : public WindowHandler {
 public:
  WindowHandlerWayland();
  ~WindowHandlerWayland() override;

  bool Initialize(const WindowParameters& window_params) override;
  void Destroy() override;
  bool HandleMessages() override;
  bool HandleOSMessages() override;
  bool DeviceOk() override;
  void ToggleFullScreen() override;

  void* GetNativeHandle() override;

  void FinalizeMouseCursor() override;
  void SetWindowTitle(std::string_view title) override;

  void* GetWaylandDisplay() override { return display_; }
  void* GetWaylandSurface() override { return surface_; }

  virtual LRESULT WindowProc(UINT u_msg, WPARAM w_param, LPARAM l_param);

  // Dynamic input regions for Wayland overlay click-through
  void SetInputRegion(const std::vector<math::Rect>& rects);
  void ClearInputRegion();
  void SetKeyboardInteractivity(bool interactive) override;
  bool GetClipboardText(std::string& out_text) override;
  bool SetClipboardText(std::string_view text) override;
  bool IsRightMouseButtonDown() const override { return right_button_down_; }
  void OpenUrl(std::string_view url) override;

  // Registry callbacks
  static void RegistryHandleGlobal(void* data, wl_registry* registry,
                                   uint32_t name, const char* interface,
                                   uint32_t version);
  static void RegistryHandleGlobalRemove(void* data, wl_registry* registry,
                                         uint32_t name);

  // Layer surface callbacks
  static void LayerSurfaceHandleConfigure(void* data,
                                          zwlr_layer_surface_v1* layer_surface,
                                          uint32_t serial, uint32_t width,
                                          uint32_t height);
  static void LayerSurfaceHandleClosed(void* data,
                                       zwlr_layer_surface_v1* layer_surface);

  // Seat callbacks
  static void SeatHandleCapabilities(void* data, wl_seat* seat,
                                     uint32_t capabilities);
  static void SeatHandleName(void* data, wl_seat* seat, const char* name);

  // Pointer callbacks
  static void PointerHandleEnter(void* data, wl_pointer* pointer,
                                 uint32_t serial, wl_surface* surface,
                                 wl_fixed_t sx, wl_fixed_t sy);
  static void PointerHandleLeave(void* data, wl_pointer* pointer,
                                 uint32_t serial, wl_surface* surface);
  static void PointerHandleMotion(void* data, wl_pointer* pointer,
                                  uint32_t time, wl_fixed_t sx, wl_fixed_t sy);
  static void PointerHandleButton(void* data, wl_pointer* pointer,
                                  uint32_t serial, uint32_t time,
                                  uint32_t button, uint32_t state);
  static void PointerHandleAxis(void* data, wl_pointer* pointer, uint32_t time,
                                uint32_t axis, wl_fixed_t value);
  static void PointerHandleFrame(void* data, wl_pointer* pointer);
  static void PointerHandleAxisSource(void* data, wl_pointer* pointer,
                                      uint32_t axis_source);
  static void PointerHandleAxisStop(void* data, wl_pointer* pointer,
                                    uint32_t time, uint32_t axis);
  static void PointerHandleAxisDiscrete(void* data, wl_pointer* pointer,
                                        uint32_t axis, int32_t discrete);

  // Keyboard callbacks
  static void KeyboardHandleKeymap(void* data, wl_keyboard* keyboard,
                                   uint32_t format, int32_t fd, uint32_t size);
  static void KeyboardHandleEnter(void* data, wl_keyboard* keyboard,
                                  uint32_t serial, wl_surface* surface,
                                  wl_array* keys);
  static void KeyboardHandleLeave(void* data, wl_keyboard* keyboard,
                                  uint32_t serial, wl_surface* surface);
  static void KeyboardHandleKey(void* data, wl_keyboard* keyboard,
                                uint32_t serial, uint32_t time, uint32_t key,
                                uint32_t state);
  static void KeyboardHandleModifiers(void* data, wl_keyboard* keyboard,
                                      uint32_t serial, uint32_t mods_depressed,
                                      uint32_t mods_latched,
                                      uint32_t mods_locked, uint32_t group);
  static void KeyboardHandleRepeatInfo(void* data, wl_keyboard* keyboard,
                                       int32_t rate, int32_t delay);

  // Data device / clipboard callbacks
  static void DataDeviceHandleOffer(void* data, wl_data_device* device,
                                    wl_data_offer* offer);
  static void DataDeviceHandleEnter(void* data, wl_data_device* device,
                                    uint32_t serial, wl_surface* surface,
                                    wl_fixed_t x, wl_fixed_t y,
                                    wl_data_offer* offer);
  static void DataDeviceHandleLeave(void* data, wl_data_device* device);
  static void DataDeviceHandleMotion(void* data, wl_data_device* device,
                                     uint32_t time, wl_fixed_t x, wl_fixed_t y);
  static void DataDeviceHandleDrop(void* data, wl_data_device* device);
  static void DataDeviceHandleSelection(void* data, wl_data_device* device,
                                        wl_data_offer* offer);

  static void DataOfferHandleOffer(void* data, wl_data_offer* offer,
                                   const char* mime_type);
  static void DataOfferHandleSourceActions(void* data, wl_data_offer* offer,
                                           uint32_t source_actions);
  static void DataOfferHandleAction(void* data, wl_data_offer* offer,
                                    uint32_t dnd_action);

  static void DataSourceHandleTarget(void* data, wl_data_source* source,
                                     const char* mime_type);
  static void DataSourceHandleSend(void* data, wl_data_source* source,
                                   const char* mime_type, int32_t fd);
  static void DataSourceHandleCancelled(void* data, wl_data_source* source);
  static void DataSourceHandleDndDropPerformed(void* data,
                                               wl_data_source* source);
  static void DataSourceHandleDndFinished(void* data, wl_data_source* source);
  static void DataSourceHandleAction(void* data, wl_data_source* source,
                                     uint32_t dnd_action);

 protected:
  void HandleResize() override;
  void HandleAltEnter() override;

 private:
  // Wayland core & shell objects
  wl_display* display_ = nullptr;
  wl_registry* registry_ = nullptr;
  wl_compositor* compositor_ = nullptr;
  wl_surface* surface_ = nullptr;
  wl_shm* shm_ = nullptr;
  wl_seat* seat_ = nullptr;
  wl_pointer* pointer_ = nullptr;
  wl_keyboard* keyboard_ = nullptr;
  zwlr_layer_shell_v1* layer_shell_ = nullptr;
  zwlr_layer_surface_v1* layer_surface_ = nullptr;
  wl_data_device_manager* data_device_manager_ = nullptr;
  wl_data_device* data_device_ = nullptr;
  wl_data_offer* selection_offer_ = nullptr;
  wl_data_source* data_source_ = nullptr;

  struct OfferInfo {
    std::string mime_type;
    int priority = 0;
  };
  std::unordered_map<wl_data_offer*, OfferInfo> data_offers_;
  std::string clipboard_text_;
  uint32_t keyboard_serial_ = 0;
  bool keyboard_interactive_ = false;

  // Cursors
  wl_cursor_theme* cursor_theme_ = nullptr;
  wl_surface* cursor_surface_ = nullptr;
  uint32_t pointer_serial_ = 0;
  bool pointer_has_focus_ = false;
  bool right_button_down_ = false;
  MouseCursor last_applied_cursor_ = MouseCursor::kArrow;
  bool cursor_applied_ = false;

  // Keyboard mapping
  xkb_context* xkb_context_ = nullptr;
  xkb_keymap* xkb_keymap_ = nullptr;
  xkb_state* xkb_state_ = nullptr;

  bool configured_ = false;
  bool input_region_initialized_ = false;
  std::vector<math::Rect> last_input_region_;

  void UpdateCursor();
  void InitDataDevice();
};

}  // namespace renderer
