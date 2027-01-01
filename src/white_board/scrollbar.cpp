module;

#include <algorithm>
#include <cstdint>

#include "src/base/color.h"

module whiteboard;

import :application;
import :draw_api;
import :gui_item;
import :message;
import :message_enum;
import :scrollbar;
import :skin;
import math;

namespace gui {

using math::Point;
using math::Rect;
using math::Size;

struct ScrollController::Impl {
  static void HandleHClick(Widget& owner, const ScrollbarParams& h_bar,
                           ScrollDragMode mode) {
  switch (mode) {
    case WB_SCROLLDRAG_BUTTON1:
      owner.SetHScrollbarPos(owner.GetHScrollbarPos() -
                                 owner.GetScrollbarStep(),
                             true);
      break;
    case WB_SCROLLDRAG_BUTTON2:
      owner.SetHScrollbarPos(owner.GetHScrollbarPos() +
                                 owner.GetScrollbarStep(),
                             true);
      break;
    case WB_SCROLLDRAG_UP:
      owner.SetHScrollbarPos(owner.GetHScrollbarPos() - h_bar.view_size_, true);
      break;
    case WB_SCROLLDRAG_DOWN:
      owner.SetHScrollbarPos(owner.GetHScrollbarPos() + h_bar.view_size_, true);
      break;
    default:
      break;
  }
}

  static void HandleVClick(Widget& owner, const ScrollbarParams& v_bar,
                           ScrollDragMode mode) {
  switch (mode) {
    case WB_SCROLLDRAG_BUTTON1:
      owner.SetVScrollbarPos(owner.GetVScrollbarPos() -
                                 owner.GetScrollbarStep(),
                             true);
      break;
    case WB_SCROLLDRAG_BUTTON2:
      owner.SetVScrollbarPos(owner.GetVScrollbarPos() +
                                 owner.GetScrollbarStep(),
                             true);
      break;
    case WB_SCROLLDRAG_UP:
      owner.SetVScrollbarPos(owner.GetVScrollbarPos() - v_bar.view_size_, true);
      break;
    case WB_SCROLLDRAG_DOWN:
      owner.SetVScrollbarPos(owner.GetVScrollbarPos() + v_bar.view_size_, true);
      break;
    default:
      break;
  }
}

  static ScrollDragMode HitTestScrollbar(const Widget& owner,
                                         const ScrollbarRects& rects,
                                         const Point& screen_pos) {
  ScrollDragMode mode = WB_SCROLLDRAG_NONE;
  if (owner.ClientToScreen(rects.button1).Contains(screen_pos)) {
    mode = WB_SCROLLDRAG_BUTTON1;
  }
  if (owner.ClientToScreen(rects.scroll_up).Contains(screen_pos)) {
    mode = WB_SCROLLDRAG_UP;
  }
  if (owner.ClientToScreen(rects.thumb).Contains(screen_pos)) {
    mode = WB_SCROLLDRAG_THUMB;
  }
  if (owner.ClientToScreen(rects.scroll_down).Contains(screen_pos)) {
    mode = WB_SCROLLDRAG_DOWN;
  }
  if (owner.ClientToScreen(rects.button2).Contains(screen_pos)) {
    mode = WB_SCROLLDRAG_BUTTON2;
  }
  return mode;
}

  static bool MatchesRepeatHit(const Widget& owner, const ScrollbarRects& rects,
                               const Point& screen_pos,
                               ScrollDragMode drag_mode) {
  switch (drag_mode) {
    case WB_SCROLLDRAG_BUTTON1:
      return owner.ClientToScreen(rects.button1).Contains(screen_pos);
    case WB_SCROLLDRAG_UP:
      return owner.ClientToScreen(rects.scroll_up).Contains(screen_pos);
    case WB_SCROLLDRAG_DOWN:
      return owner.ClientToScreen(rects.scroll_down).Contains(screen_pos);
    case WB_SCROLLDRAG_BUTTON2:
      return owner.ClientToScreen(rects.button2).Contains(screen_pos);
    default:
      return false;
  }
}

  static ItemState ComputeComponentState(const Widget& owner,
                                         const ScrollController& controller,
                                         ItemVisualComponent component,
                                         const Rect& r) {
  const ScrollbarParams& h_bar = controller.horizontal;
  const ScrollbarParams& v_bar = controller.vertical;

  const bool is_h_bar = component == WB_ITEM_SCROLL_HBAR ||
                        component == WB_ITEM_SCROLL_HTHUMB ||
                        component == WB_ITEM_SCROLL_LEFT ||
                        component == WB_ITEM_SCROLL_RIGHT;
  if (!owner.MouseOver() &&
      ((is_h_bar && h_bar.drag_mode_ == WB_SCROLLDRAG_NONE) ||
       (!is_h_bar && v_bar.drag_mode_ == WB_SCROLLDRAG_NONE))) {
    return WB_STATE_NORMAL;
  }

  const Point mouse_pos = owner.GetMousePos();
  const bool hover = owner.ClientToScreen(r).Contains(mouse_pos);

  if (const Widget* capture = owner.GetMouseCaptureItem()) {
    if (h_bar.drag_mode_ == WB_SCROLLDRAG_NONE &&
        v_bar.drag_mode_ == WB_SCROLLDRAG_NONE &&
        !capture->AllowMouseHighlightWhileCaptureItem()) {
      return WB_STATE_NORMAL;
    }
  }

  if (is_h_bar && h_bar.drag_mode_ == WB_SCROLLDRAG_NONE) {
    return hover ? WB_STATE_HOVER : WB_STATE_NORMAL;
  }
  if (!is_h_bar && v_bar.drag_mode_ == WB_SCROLLDRAG_NONE) {
    return hover ? WB_STATE_HOVER : WB_STATE_NORMAL;
  }

  switch (component) {
    case WB_ITEM_SCROLL_UP:
      if (v_bar.drag_mode_ == WB_SCROLLDRAG_BUTTON1) {
        return hover ? WB_STATE_ACTIVE : WB_STATE_HOVER;
      }
      break;
    case WB_ITEM_SCROLL_DOWN:
      if (v_bar.drag_mode_ == WB_SCROLLDRAG_BUTTON2) {
        return hover ? WB_STATE_ACTIVE : WB_STATE_HOVER;
      }
      break;
    case WB_ITEM_SCROLL_LEFT:
      if (h_bar.drag_mode_ == WB_SCROLLDRAG_BUTTON1) {
        return hover ? WB_STATE_ACTIVE : WB_STATE_HOVER;
      }
      break;
    case WB_ITEM_SCROLL_RIGHT:
      if (h_bar.drag_mode_ == WB_SCROLLDRAG_BUTTON2) {
        return hover ? WB_STATE_ACTIVE : WB_STATE_HOVER;
      }
      break;
    case WB_ITEM_SCROLL_HBAR:
      if (h_bar.drag_mode_ == WB_SCROLLDRAG_UP ||
          h_bar.drag_mode_ == WB_SCROLLDRAG_DOWN) {
        return hover ? WB_STATE_ACTIVE : WB_STATE_HOVER;
      }
      if (h_bar.drag_mode_ == WB_SCROLLDRAG_THUMB) return WB_STATE_ACTIVE;
      break;
    case WB_ITEM_SCROLL_VBAR:
      if (v_bar.drag_mode_ == WB_SCROLLDRAG_UP ||
          v_bar.drag_mode_ == WB_SCROLLDRAG_DOWN) {
        return hover ? WB_STATE_ACTIVE : WB_STATE_HOVER;
      }
      if (v_bar.drag_mode_ == WB_SCROLLDRAG_THUMB) return WB_STATE_ACTIVE;
      break;
    case WB_ITEM_SCROLL_HTHUMB:
      if (h_bar.drag_mode_ == WB_SCROLLDRAG_THUMB) return WB_STATE_ACTIVE;
      break;
    case WB_ITEM_SCROLL_VTHUMB:
      if (v_bar.drag_mode_ == WB_SCROLLDRAG_THUMB) return WB_STATE_ACTIVE;
      break;
    default:
      break;
  }

  return WB_STATE_NORMAL;
}

  static void DrawButton(Widget& owner, const ScrollController& controller,
                         DrawAPI* api, const ScrollbarParams& s, const Rect& r,
                         ItemVisualComponent button) {
  const ItemState state = ComputeComponentState(owner, controller, button, r);
  const SkinElementId button_skin =
      owner.GetDisplayDescriptor().GetSkin(state, button);

  if (button_skin == 0xffffffff) {
    Color color{0xff999999};
    if (state == WB_STATE_HOVER) color = Color{0xff1c97ea};
    if (state == WB_STATE_ACTIVE) color = Color{0xff007acc};
    if (!ScrollController::IsRequired(s)) color = Color{0xff555558};

    const Point margin(4, 4);
    api->DrawRect(Rect(r.TopLeft() + margin, r.BottomRight() - margin), color);
  } else if (Application* app = owner.GetApplication(); app && app->GetSkin()) {
    app->GetSkin()->RenderElement(api, button_skin, r);
  }
}

  static void DrawAxis(Widget& owner, const ScrollController& controller,
                       DrawAPI* api, const ScrollbarParams& params,
                       const ScrollbarRects& rects,
                       ItemVisualComponent bar_comp,
                       ItemVisualComponent thumb_comp,
                       ItemVisualComponent btn1_comp,
                       ItemVisualComponent btn2_comp,
                       const Point& thumb_margin) {
  const Rect pr = api->GetParentCropRect();
  const Rect prev_crop = api->GetCropRect();
  const Size real_client_size =
      owner.GetPositionDescriptor()
          .GetPadding(owner.GetWindowRect().Size(), owner.GetBorderSizes())
          .Size();
  const Rect real_client_rect =
      owner.ClientToScreen(
          Rect(0, 0, real_client_size.x, real_client_size.y)) |
      pr;
  api->SetParentCropRect(real_client_rect);
  api->SetCropRect(real_client_rect);

  // Draw background track.
  const Rect background_rect(rects.button1.TopLeft(),
                             rects.button2.BottomRight());
  const ItemState bg_state =
      ComputeComponentState(owner, controller, bar_comp, background_rect);
  const SkinElementId bg_skin =
      owner.GetDisplayDescriptor().GetSkin(bg_state, bar_comp);

  if (bg_skin == 0xffffffff) {
    api->DrawRect(background_rect, Color{0xff3e3e42});
  } else if (Application* app = owner.GetApplication(); app && app->GetSkin()) {
    app->GetSkin()->RenderElement(api, bg_skin, background_rect);
  }

  // Draw thumb.
  if (ScrollController::IsRequired(params) && rects.thumb.Width() > 0 &&
      rects.thumb.Height() > 0) {
    const ItemState thumb_state =
        ComputeComponentState(owner, controller, thumb_comp, rects.thumb);
    const SkinElementId thumb_skin =
        owner.GetDisplayDescriptor().GetSkin(thumb_state, thumb_comp);

    if (thumb_skin == 0xffffffff) {
      Color color{0xff686868};
      if (thumb_state == WB_STATE_HOVER) color = Color{0xff9e9e9e};
      if (thumb_state == WB_STATE_ACTIVE) color = Color{0xffefebef};

      api->DrawRect(Rect(rects.thumb.TopLeft() + thumb_margin,
                         rects.thumb.BottomRight() - thumb_margin),
                    color);
    } else if (Application* app = owner.GetApplication();
               app && app->GetSkin()) {
      app->GetSkin()->RenderElement(api, thumb_skin, rects.thumb);
    }
  }

  // Draw end buttons.
  DrawButton(owner, controller, api, params, rects.button2, btn2_comp);
  DrawButton(owner, controller, api, params, rects.button1, btn1_comp);

  api->SetParentCropRect(pr);
  api->SetCropRect(prev_crop);
  }
};

bool ScrollController::IsRequired(const ScrollbarParams& s) {
  return s.view_size_ < s.max_scroll_ - s.min_scroll_ ||
         (s.scroll_pos_ < s.min_scroll_ &&
          s.scroll_pos_ + s.view_size_ < s.max_scroll_) ||
         (s.scroll_pos_ > s.max_scroll_ - s.view_size_ &&
          s.scroll_pos_ > s.min_scroll_);
}

void ScrollController::ComputeThumb(const ScrollbarParams& s,
                                    const ScrollbarMetrics& metrics,
                                    int32_t* a1, int32_t* a2,
                                    int32_t* thumb_size, int32_t* thumb_pos) {
  *a1 += metrics.button_size;
  *a2 -= metrics.button_size;

  const int32_t track_size = std::max(0, *a2 - *a1);
  const int32_t mi = s.min_scroll_;
  const int32_t ma = s.max_scroll_;

  const float scrollsize = static_cast<float>(ma - mi);
  const float scrollable = scrollsize - static_cast<float>(s.view_size_);

  const float rs =
      scrollsize > 0.0f
          ? std::clamp(static_cast<float>(s.view_size_) / scrollsize, 0.0f,
                       1.0f)
          : 1.0f;
  const float rp =
      scrollable > 0.0f
          ? std::clamp(static_cast<float>(s.scroll_pos_ - mi) / scrollable,
                       0.0f, 1.0f)
          : 0.0f;

  *thumb_size = static_cast<int32_t>(
      std::max(static_cast<float>(metrics.thumb_min_size), rs * track_size));
  const int32_t travel = std::max(0, track_size - *thumb_size);
  *thumb_pos = static_cast<int32_t>(travel * rp) + *a1;
}

int32_t ScrollController::CalculateMovement(const ScrollbarParams& s,
                                            const ScrollbarMetrics& metrics,
                                            int32_t scrollbar_size,
                                            int32_t delta) {
  int32_t a1 = 0;
  int32_t a2 = scrollbar_size;
  int32_t thumb_size = 0;
  int32_t thumb_pos = 0;
  ComputeThumb(s, metrics, &a1, &a2, &thumb_size, &thumb_pos);

  const int32_t mi = s.min_scroll_;
  const int32_t ma = s.max_scroll_;
  const float scrollsize = static_cast<float>(ma - mi);
  const float scrollable = scrollsize - static_cast<float>(s.view_size_);
  const int32_t track_range = a2 - thumb_size - a1;

  if (track_range <= 0 || scrollable <= 0.0f) {
    int32_t new_scroll_pos = s.scroll_pos_;
    if (s.scroll_pos_ + s.view_size_ > s.max_scroll_) {
      new_scroll_pos = s.max_scroll_ - s.view_size_;
    }
    if (new_scroll_pos < s.min_scroll_) {
      new_scroll_pos = s.min_scroll_;
    }
    return new_scroll_pos;
  }

  const float sp = std::clamp(
      static_cast<float>(s.drag_start_position_ - mi) / scrollable, 0.0f, 1.0f);
  const auto thumb_pos_start = static_cast<int32_t>(track_range * sp);
  const int32_t thumb_pos_delta =
      std::clamp(thumb_pos_start + delta, 0, track_range);
  return static_cast<int32_t>(
             (thumb_pos_delta / static_cast<float>(track_range)) * scrollable) +
         mi;
}

void ScrollController::AdjustAxisForScrollbar(ScrollbarParams& s,
                                              int32_t scrollbar_size,
                                              int32_t* edge, bool needed) {
  if (!s.enabled_) {
    if (s.visible_) {
      *edge += scrollbar_size;
      s.visible_ = false;
    }
  } else if (!s.dynamic_) {
    if (!s.visible_) {
      *edge -= scrollbar_size;
      s.visible_ = true;
    }
  } else if (needed != s.visible_) {
    if (s.visible_) {
      *edge += scrollbar_size;
    } else {
      *edge -= scrollbar_size;
    }
    s.visible_ = !s.visible_;
  }
}

bool ScrollController::GetHRects(const Rect& client_rect,
                                 const ScrollbarMetrics& metrics,
                                 ScrollbarRects* out) const {
  if (!horizontal.enabled_ || !horizontal.visible_ || !out) return false;

  Rect r(client_rect.BottomLeft(),
         client_rect.BottomRight() + Point(0, metrics.size));
  out->button1 = Rect(r.TopLeft(), r.BottomLeft() + Point(metrics.button_size, 0));
  out->button2 =
      Rect(r.TopRight() - Point(metrics.button_size, 0), r.BottomRight());

  int32_t thumb_size = 0;
  int32_t thumb_pos = 0;
  ComputeThumb(horizontal, metrics, &r.x1, &r.x2, &thumb_size, &thumb_pos);
  if (IsRequired(horizontal)) {
    out->scroll_up = Rect(r.x1, r.y1, thumb_pos, r.y2);
    out->thumb = Rect(thumb_pos, r.y1, thumb_pos + thumb_size, r.y2);
    out->scroll_down = Rect(thumb_pos + thumb_size, r.y1, r.x2, r.y2);
  } else {
    out->scroll_up = out->thumb = out->scroll_down = Rect(1, 1, -1, -1);
  }
  return true;
}

bool ScrollController::GetVRects(const Rect& client_rect,
                                 const ScrollbarMetrics& metrics,
                                 ScrollbarRects* out) const {
  if (!vertical.enabled_ || !vertical.visible_ || !out) return false;

  Rect r(client_rect.TopRight(),
         client_rect.BottomRight() + Point(metrics.size, 0));
  out->button1 = Rect(r.TopLeft(), r.TopRight() + Point(0, metrics.button_size));
  out->button2 =
      Rect(r.BottomLeft() - Point(0, metrics.button_size), r.BottomRight());

  int32_t thumb_size = 0;
  int32_t thumb_pos = 0;
  ComputeThumb(vertical, metrics, &r.y1, &r.y2, &thumb_size, &thumb_pos);
  if (IsRequired(vertical)) {
    out->scroll_up = Rect(r.x1, r.y1, r.x2, thumb_pos);
    out->thumb = Rect(r.x1, thumb_pos, r.x2, thumb_pos + thumb_size);
    out->scroll_down = Rect(r.x1, thumb_pos + thumb_size, r.x2, r.y2);
  } else {
    out->scroll_up = out->thumb = out->scroll_down = Rect(1, 1, -1, -1);
  }
  return true;
}

bool ScrollController::AdjustClientRect(Rect* client_rect,
                                        int32_t scrollbar_size) {
  const Rect before = *client_rect;
  AdjustAxisForScrollbar(vertical, scrollbar_size, &client_rect->x2,
                         IsRequired(vertical));
  AdjustAxisForScrollbar(horizontal, scrollbar_size, &client_rect->y2,
                         IsRequired(horizontal));
  return *client_rect != before;
}

bool ScrollController::RecalculateClientRect(Rect* client_rect,
                                             int32_t scrollbar_size) {
  const bool prev_h_visible = horizontal.visible_;
  const bool prev_v_visible = vertical.visible_;

  horizontal.visible_ = false;
  vertical.visible_ = false;
  AdjustAxisForScrollbar(vertical, scrollbar_size, &client_rect->x2,
                         IsRequired(vertical));
  AdjustAxisForScrollbar(horizontal, scrollbar_size, &client_rect->y2,
                         IsRequired(horizontal));
  return horizontal.visible_ != prev_h_visible ||
         vertical.visible_ != prev_v_visible;
}

bool ScrollController::HandleMessage(Widget& owner, const Message& message,
                                     const ScrollbarMetrics& metrics) {
  switch (message.Get()) {
    case WBM_LEFTBUTTONDOWN:
      if (owner.GetMouseItem() == &owner) {
        ScrollbarRects rects;
        const Point mp = message.GetPosition();
        if (GetHRects(owner.GetClientRect(), metrics, &rects)) {
          const ScrollDragMode mode = Impl::HitTestScrollbar(owner, rects, mp);
          if (mode != WB_SCROLLDRAG_NONE) {
            horizontal.drag_mode_ = mode;
            horizontal.drag_start_position_ = horizontal.scroll_pos_;
            Impl::HandleHClick(owner, horizontal, mode);
            owner.SetCapture();
            return true;
          }
        }
        if (GetVRects(owner.GetClientRect(), metrics, &rects)) {
          const ScrollDragMode mode = Impl::HitTestScrollbar(owner, rects, mp);
          if (mode != WB_SCROLLDRAG_NONE) {
            vertical.drag_mode_ = mode;
            vertical.drag_start_position_ = vertical.scroll_pos_;
            Impl::HandleVClick(owner, vertical, mode);
            owner.SetCapture();
            return true;
          }
        }
      }
      return false;

    case WBM_LEFTBUTTONREPEAT:
      if (owner.GetMouseItem() == &owner) {
        if (horizontal.drag_mode_ != WB_SCROLLDRAG_NONE &&
            horizontal.drag_mode_ != WB_SCROLLDRAG_THUMB) {
          ScrollbarRects rects;
          if (GetHRects(owner.GetClientRect(), metrics, &rects) &&
              Impl::MatchesRepeatHit(owner, rects, message.GetPosition(),
                                     horizontal.drag_mode_)) {
            Impl::HandleHClick(owner, horizontal, horizontal.drag_mode_);
          }
          return true;
        }
        if (vertical.drag_mode_ != WB_SCROLLDRAG_NONE &&
            vertical.drag_mode_ != WB_SCROLLDRAG_THUMB) {
          ScrollbarRects rects;
          if (GetVRects(owner.GetClientRect(), metrics, &rects) &&
              Impl::MatchesRepeatHit(owner, rects, message.GetPosition(),
                                     vertical.drag_mode_)) {
            Impl::HandleVClick(owner, vertical, vertical.drag_mode_);
          }
          return true;
        }
      }
      return false;

    case WBM_MOUSEMOVE:
      if (owner.GetMouseCaptureItem() == &owner && IsDragged()) {
        Application* app = owner.GetApplication();
        if (!app) return true;
        const Point md = message.GetPosition() - app->GetLeftDownPos();

        if (horizontal.drag_mode_ == WB_SCROLLDRAG_THUMB) {
          const int32_t new_pos = CalculateMovement(
              horizontal, metrics, owner.GetClientRect().Width(), md.x);
          horizontal.scroll_pos_ = new_pos;
          app->Send(Message(app, WBM_HSCROLL, owner.GetGuid(), new_pos));
        }
        if (vertical.drag_mode_ == WB_SCROLLDRAG_THUMB) {
          const int32_t new_pos = CalculateMovement(
              vertical, metrics, owner.GetClientRect().Height(), md.y);
          vertical.scroll_pos_ = new_pos;
          app->Send(Message(app, WBM_VSCROLL, owner.GetGuid(), new_pos));
        }
        return true;
      }
      return false;

    case WBM_LEFTBUTTONUP:
      if (owner.GetMouseCaptureItem() == &owner && IsDragged()) {
        ClearDrag();
        if (Application* app = owner.GetApplication()) {
          app->ReleaseCapture();
        }
        return true;
      }
      return false;

    default:
      return false;
  }
}

void ScrollController::Draw(Widget& owner, DrawAPI* api,
                            const ScrollbarMetrics& metrics) {
  if (!api) return;

  ScrollbarRects rects;
  if (GetHRects(owner.GetClientRect(), metrics, &rects)) {
    Impl::DrawAxis(owner, *this, api, horizontal, rects, WB_ITEM_SCROLL_HBAR,
                   WB_ITEM_SCROLL_HTHUMB, WB_ITEM_SCROLL_LEFT,
                   WB_ITEM_SCROLL_RIGHT, Point(0, 4));
  }
  if (GetVRects(owner.GetClientRect(), metrics, &rects)) {
    Impl::DrawAxis(owner, *this, api, vertical, rects, WB_ITEM_SCROLL_VBAR,
                   WB_ITEM_SCROLL_VTHUMB, WB_ITEM_SCROLL_UP,
                   WB_ITEM_SCROLL_DOWN, Point(4, 0));
  }
}

}  // namespace gui
