module;

#include <cstdint>

export module whiteboard:scrollbar;

import math;

export namespace gui {

class DrawAPI;
class Message;
class Widget;

enum ScrollDragMode {
  WB_SCROLLDRAG_NONE = 0,
  WB_SCROLLDRAG_BUTTON1,
  WB_SCROLLDRAG_UP,
  WB_SCROLLDRAG_THUMB,
  WB_SCROLLDRAG_DOWN,
  WB_SCROLLDRAG_BUTTON2,
};

class ScrollbarParams {
 public:
  ScrollbarParams()
      : enabled_(false),
        dynamic_(false),
        visible_(false),
        min_scroll_(0),
        max_scroll_(0),
        scroll_pos_(0),
        view_size_(0),
        drag_mode_(WB_SCROLLDRAG_NONE),
        drag_start_position_(0) {}

  bool enabled_;  // determines whether the scrollbar will be displayed at all
  bool dynamic_;  // if true the scrollbar disappears when not needed
  bool visible_;  // if true the client area has been adjusted so the scrollbar
                  // can fit

  // position data
  int32_t min_scroll_, max_scroll_;
  int32_t scroll_pos_;
  int32_t view_size_;

  // dragging data
  ScrollDragMode drag_mode_;
  int32_t drag_start_position_;
};

struct ScrollbarMetrics {
  int32_t size = 16;
  int32_t button_size = 16;
  int32_t thumb_min_size = 4;
};

struct ScrollbarRects {
  math::Rect button1;
  math::Rect scroll_up;
  math::Rect thumb;
  math::Rect scroll_down;
  math::Rect button2;
};

class ScrollController {
 public:
  ScrollbarParams horizontal;
  ScrollbarParams vertical;

  static bool IsRequired(const ScrollbarParams& s);
  static void ComputeThumb(const ScrollbarParams& s,
                           const ScrollbarMetrics& metrics, int32_t* a1,
                           int32_t* a2, int32_t* thumb_size,
                           int32_t* thumb_pos);
  static int32_t CalculateMovement(const ScrollbarParams& s,
                                   const ScrollbarMetrics& metrics,
                                   int32_t scrollbar_size, int32_t delta);
  static void AdjustAxisForScrollbar(ScrollbarParams& s, int32_t scrollbar_size,
                                     int32_t* edge, bool needed);

  bool GetHRects(const math::Rect& client_rect, const ScrollbarMetrics& metrics,
                 ScrollbarRects* out) const;
  bool GetVRects(const math::Rect& client_rect, const ScrollbarMetrics& metrics,
                 ScrollbarRects* out) const;

  [[nodiscard]] bool IsDragged() const {
    return horizontal.drag_mode_ != WB_SCROLLDRAG_NONE ||
           vertical.drag_mode_ != WB_SCROLLDRAG_NONE;
  }
  void ClearDrag() {
    horizontal.drag_mode_ = WB_SCROLLDRAG_NONE;
    vertical.drag_mode_ = WB_SCROLLDRAG_NONE;
  }
  [[nodiscard]] bool AnyEnabled() const {
    return horizontal.enabled_ || vertical.enabled_;
  }
  [[nodiscard]] bool AnyVisible() const {
    return horizontal.visible_ || vertical.visible_;
  }

  // Adjusts *client_rect for current enabled/dynamic/required scrollbar state.
  // Returns true if *client_rect changed.
  bool AdjustClientRect(math::Rect* client_rect, int32_t scrollbar_size);

  // Resets scrollbar visibility flags and recomputes *client_rect.
  // Returns true if either scrollbar's visibility changed.
  bool RecalculateClientRect(math::Rect* client_rect, int32_t scrollbar_size);

  bool HandleMessage(Widget& owner, const Message& message,
                     const ScrollbarMetrics& metrics);
  void Draw(Widget& owner, DrawAPI* api, const ScrollbarMetrics& metrics);

 private:
  struct Impl;
};

using ScrollState = ScrollController;

}  // namespace gui
