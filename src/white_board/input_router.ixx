module;

#include <cstdint>

export module whiteboard:input_router;

import :gui_item;
import :message_enum;
import math;

export namespace gui {

class Application;

enum class MouseClickRepeatMode : uint8_t {
  WB_MCR_OFF = 0,
  WB_MCR_LEFT = 1,
  WB_MCR_RIGHT = 2,
  WB_MCR_MIDDLE = 3
};

class InputRouter {
 public:
  InputRouter() = default;

  void Reset();

  [[nodiscard]] WBGUID GetMouseItemGuid() const { return mouse_item_guid_; }
  void SetMouseItemGuid(WBGUID guid) { mouse_item_guid_ = guid; }

  [[nodiscard]] WBGUID GetMouseCaptureGuid() const {
    return mouse_capture_item_guid_;
  }
  void SetMouseCaptureGuid(WBGUID guid) { mouse_capture_item_guid_ = guid; }

  [[nodiscard]] WBGUID GetFocusedItemGuid() const { return focused_item_guid_; }
  void SetFocusedItemGuid(WBGUID guid) { focused_item_guid_ = guid; }

  [[nodiscard]] bool GetCtrlState() const { return ctrl_; }
  [[nodiscard]] bool GetAltState() const { return alt_; }
  [[nodiscard]] bool GetShiftState() const { return shift_; }
  [[nodiscard]] bool GetLeftButtonState() const { return left_; }
  [[nodiscard]] bool GetRightButtonState() const { return right_; }
  [[nodiscard]] bool GetMiddleButtonState() const { return middle_; }

  void SetModifierStates(bool alt, bool ctrl, bool shift) {
    alt_ = alt;
    ctrl_ = ctrl;
    shift_ = shift;
  }
  void SetCtrl(bool v) { ctrl_ = v; }
  void SetAlt(bool v) { alt_ = v; }
  void SetShift(bool v) { shift_ = v; }

  [[nodiscard]] int32_t GetKeyboardState() const {
    return (alt_ * WB_KBSTATE_ALT) | (ctrl_ * WB_KBSTATE_CTRL) |
           (shift_ * WB_KBSTATE_SHIFT);
  }

  void OnMouseButtonDown(MouseClickRepeatMode mode, int64_t now_ms,
                         int32_t initial_delay_ms);
  // Returns true if no mouse buttons remain pressed.
  [[nodiscard]] bool OnMouseButtonUp(MouseClickRepeatMode mode);
  [[nodiscard]] MessageType PollClickRepeat(int64_t now_ms,
                                            int32_t repeat_interval_ms);
  void ClearButtonsAndRepeat();

  [[nodiscard]] bool IsReleasingOSCapture() const {
    return releasing_os_capture_;
  }
  void SetReleasingOSCapture(bool v) { releasing_os_capture_ = v; }

  Widget* SetCapture(Application& app, Widget* capturer, bool destroying);
  bool ReleaseCapture(Application& app, bool destroying);
  void OnCancelInput(Application& app, bool destroying,
                     bool release_os_capture);
  void UpdateHover(Application& app, const math::Point& mouse_pos,
                   bool destroying);

 private:
  WBGUID mouse_capture_item_guid_ = 0;
  WBGUID mouse_item_guid_ = 0;
  WBGUID focused_item_guid_ = 0;

  bool alt_ = false;
  bool ctrl_ = false;
  bool shift_ = false;
  bool left_ = false;
  bool middle_ = false;
  bool right_ = false;

  bool updating_mouse_item_ = false;
  bool mouse_item_update_pending_ = false;
  bool releasing_os_capture_ = false;

  MouseClickRepeatMode click_repeater_mode_ = MouseClickRepeatMode::WB_MCR_OFF;
  int64_t next_repeated_click_time_ = 0;
};

}  // namespace gui
