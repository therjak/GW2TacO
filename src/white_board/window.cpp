module;
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "src/base/color.h"
#include "src/core2/window_handler.h"

module whiteboard;

import :application;
import :font;
import :style_parser;
import :window;

using math::Point;
using math::Rect;
using math::Size;

namespace gui {

uint32_t Window::GetBorderSelectionArea(const Point& mousepos) {
  if (GetMouseItem() != this) return 0;

  const Rect r = GetScreenRect();

  if ((r + Rect(-border_width_, -border_width_, -border_width_, -border_width_))
          .Contains(mousepos)) {
    return 0;
  }

  uint32_t result = 0;

  if (r.x1 + corner_selection_size_ > mousepos.x) result |= WB_DRAGMODE_LEFT;
  if (r.x2 - corner_selection_size_ < mousepos.x) result |= WB_DRAGMODE_RIGHT;
  if (r.y1 + corner_selection_size_ > mousepos.y) result |= WB_DRAGMODE_TOP;
  if (r.y2 - corner_selection_size_ < mousepos.y) result |= WB_DRAGMODE_BOTTOM;

  return result;
}

Rect Window::GetElementPos(WindowElement Element) {
  Rect fallback;
  switch (Element) {
    case WindowElement::WB_WINELEMENT_CLOSE:
    case WindowElement::WB_WINELEMENT_MINIMIZE:
    case WindowElement::WB_WINELEMENT_INFO:
      fallback = Rect(0, 0, 5, 5);
      break;
    case WindowElement::WB_WINELEMENT_TITLE:
      fallback = Rect(0, 0, GetWindowRect().Width(), 15);
      break;
    default:
      return {};
  }

  if (const auto it = elements_.find(Element); it != elements_.end()) {
    return it->second.position_descriptor_.GetPosition(
               GetWindowRect().Size(), Size(0, 0), fallback) +
           GetWindowRect().TopLeft();
  }

  return fallback + GetWindowRect().TopLeft();
}

void Window::OnDraw(DrawAPI* API) {
  const ItemState i = GetState();
  const auto text_transform = static_cast<TextTransform>(
      GetDisplayDescriptor().GetValue(i, WB_ITEM_TEXTTRANSFORM));

  DrawBackground(API);

  // title text
  if ((style_ & WB_WINDOW_TITLE)) {
    const auto title_it = elements_.find(WindowElement::WB_WINELEMENT_TITLE);
    CssPropertyBatch* title_props =
        (title_it != elements_.end()) ? &title_it->second : nullptr;

    Font* Font = title_props ? title_props->GetFont(GetApplication(), i)
                             : GetFont(i);
    if (Font) {
      Rect titlepos = GetElementPos(WindowElement::WB_WINELEMENT_TITLE);
      if (title_props) {
        titlepos = title_props->position_descriptor_.GetPadding(
                       titlepos.Size(), Rect(0, 0, 0, 0)) +
                   titlepos.TopLeft();
      }
      const Rect r = API->GetCropRect();
      API->SetCropRect(ClientToScreen(titlepos));

      const int32_t raw_transform =
          title_props ? title_props->display_descriptor_.GetValue(
                            i, WB_ITEM_TEXTTRANSFORM)
                      : -1;
      const TextTransform title_transform =
          raw_transform >= 0 ? static_cast<TextTransform>(raw_transform)
                             : text_transform;
      const TextAlignmentX align_x = title_props
                                         ? title_props->text_align_x_
                                         : GetCSSProperties().text_align_x_;
      const TextAlignmentY align_y = title_props
                                         ? title_props->text_align_y_
                                         : GetCSSProperties().text_align_y_;
      const Color title_color =
          title_props
              ? title_props->display_descriptor_.GetColor(i, WB_ITEM_FONTCOLOR)
              : GetDisplayDescriptor().GetColor(i, WB_ITEM_FONTCOLOR);

      const Point TitlePos = Font->GetTextPosition(
          window_title_, titlepos, align_x, align_y, title_transform);
      Font->Write(API, window_title_, TitlePos, title_color, title_transform);
      API->SetCropRect(r);
    }
  }

  bool MouseOverButton = false;

  // close button
  if (style_ & WB_WINDOW_CLOSEABLE) {
    const Rect closebuttonpos =
        GetElementPos(WindowElement::WB_WINELEMENT_CLOSE);

    ItemState buttonstate = WB_STATE_NORMAL;
    if (GetMouseItem() == this) {
      if (closebuttonpos.Contains(ScreenToClient(GetMousePos()))) {
        MouseOverButton = true;
        if (GetMouseCaptureItem() == this) {
          buttonstate = WB_STATE_ACTIVE;
        } else {
          buttonstate = WB_STATE_HOVER;
        }
      }
    }

    if (elements_.find(WindowElement::WB_WINELEMENT_CLOSE) != elements_.end()) {
      if (elements_[WindowElement::WB_WINELEMENT_CLOSE]
              .display_descriptor_.GetSkin(
                  buttonstate, WB_ITEM_BACKGROUNDIMAGE) != 0xffffffff) {
        const int x = 0;
      }

      DrawBackgroundItem(
          API,
          elements_[WindowElement::WB_WINELEMENT_CLOSE].display_descriptor_,
          closebuttonpos, buttonstate);

      Font* Font = GetFont(i);
      if (elements_[WindowElement::WB_WINELEMENT_CLOSE]
              .display_descriptor_.GetSkin(
                  buttonstate, WB_ITEM_BACKGROUNDIMAGE) == 0xffffffff) {
        if (Font) Font->Write(API, "X", Font->GetCenter("X", closebuttonpos));
      }
    }
  }

  DrawBorder(API);

  if (MouseOverButton || !(style_ & WB_WINDOW_RESIZABLE)) return;
  if (GetMouseCaptureItem() && GetMouseCaptureItem() != this) return;
  if (ScrollbarDragged()) return;

  // change mouse cursor
  int32_t border = drag_mode_;
  if (!border) border = GetBorderSelectionArea(GetMousePos());

  if ((border & WB_DRAGMODE_LEFT) || (border & WB_DRAGMODE_RIGHT)) {
    SelectMouseCursor(renderer::MouseCursor::kSizeWe);
  }
  if ((border & WB_DRAGMODE_TOP) || (border & WB_DRAGMODE_BOTTOM)) {
    SelectMouseCursor(renderer::MouseCursor::kSizeNs);
  }
  if (((border & WB_DRAGMODE_LEFT) && (border & WB_DRAGMODE_TOP)) ||
      ((border & WB_DRAGMODE_RIGHT) && (border & WB_DRAGMODE_BOTTOM))) {
    SelectMouseCursor(renderer::MouseCursor::kSizeNwSe);
  }
  if (((border & WB_DRAGMODE_LEFT) && (border & WB_DRAGMODE_BOTTOM)) ||
      ((border & WB_DRAGMODE_RIGHT) && (border & WB_DRAGMODE_TOP))) {
    SelectMouseCursor(renderer::MouseCursor::kSizeNeSw);
  }
}

Window::Window(const TCHAR* txt, uint32_t style)
    : GuiType(),
      style_(style),
      title_bar_height_(style & WB_WINDOW_TITLE ? 12 : 0),
      min_size_(corner_selection_size_ * 2 + 1, corner_selection_size_ * 2 + 1),
      window_title_(txt ? txt : "") {}

Window::~Window() = default;

void Window::OnCaptureLost() {
  Widget::OnCaptureLost();
  drag_mode_ = 0;
}

void Window::ResetStyles() {
  Widget::ResetStyles();
  elements_.clear();
  auto& element = elements_[WindowElement::WB_WINELEMENT_CLOSE];
  auto& pdescriptor = element.position_descriptor_;
  pdescriptor.SetMetric(PositionType::WB_MARGIN_TOP, MetricType::WB_PIXELS, 3);
  pdescriptor.SetMetric(PositionType::WB_MARGIN_RIGHT, MetricType::WB_PIXELS,
                        3);
  pdescriptor.SetMetric(PositionType::WB_WIDTH, MetricType::WB_PIXELS, 11);
  pdescriptor.SetMetric(PositionType::WB_HEIGHT, MetricType::WB_PIXELS, 11);
  auto& ddescriptor = element.display_descriptor_;
  ddescriptor.SetValue(WB_STATE_NORMAL, WB_ITEM_BACKGROUNDCOLOR, 0xff2d2d30);
  ddescriptor.SetValue(WB_STATE_ACTIVE, WB_ITEM_BACKGROUNDCOLOR, 0xff1c97ea);
  ddescriptor.SetValue(WB_STATE_HOVER, WB_ITEM_BACKGROUNDCOLOR, 0xff3e3e40);

  GetDisplayDescriptor().SetValue(WB_STATE_NORMAL, WB_ITEM_BACKGROUNDCOLOR,
                                  0xff2d2d30);
  GetDisplayDescriptor().SetValue(WB_STATE_ACTIVE, WB_ITEM_BACKGROUNDCOLOR,
                                  0xff007acc);
  GetDisplayDescriptor().SetValue(WB_STATE_NORMAL, WB_ITEM_BORDERCOLOR,
                                  0xff424245);
  GetDisplayDescriptor().SetValue(WB_STATE_ACTIVE, WB_ITEM_BORDERCOLOR,
                                  0xff007acc);

  SetBorderSizes(1, 1, 1, 1);
  SetClientPadding(border_width_ - 1, title_bar_height_ + border_width_ - 1,
                   border_width_ - 1, border_width_ - 1);
}

bool Window::Initialize(Widget* Parent, const Rect& Position) {
  if (!Widget::Initialize(Parent, Position)) return false;
  ResetStyles();
  return true;
}

bool Window::MessageProc(const Message& message) {
  switch (message.Get()) {
    case WBM_LEFTBUTTONDOWN:
      if (Widget::MessageProc(message)) return true;
      if (GetMouseItem() == this) {
        if (style_ & WB_WINDOW_CLOSEABLE) {
          if (GetElementPos(WindowElement::WB_WINELEMENT_CLOSE)
                  .Contains(ScreenToClient(message.GetPosition()))) {
            drag_mode_ = WB_DRAGMODE_CLOSEBUTTON;
            SetCapture();
            SavePosition();
            return true;
          }
        }

        if (style_ & WB_WINDOW_RESIZABLE) {
          const uint32_t area = GetBorderSelectionArea(message.GetPosition());
          if (area & WB_DRAGMASK) {
            drag_mode_ = area;
            SetCapture();
            SavePosition();
            return true;
          }
        }

        if (style_ & WB_WINDOW_MOVEABLE) {
          if (!GetClientRect().Contains(
                  ScreenToClient(message.GetPosition()))) {
            drag_mode_ = WB_DRAGMODE_MOVE;
            SetCapture();
            SavePosition();
            return true;
          }
        }

        drag_mode_ = 0;
      }
      return false;

    case WBM_MOUSEMOVE:
      if (Widget::MessageProc(message)) return true;
      if (Application* app = GetApplication();
          app && GetMouseCaptureItem() == this) {
        if (drag_mode_ == WB_DRAGMODE_MOVE && (style_ & WB_WINDOW_MOVEABLE)) {
          SetPosition(GetSavedPosition() - app->GetLeftDownPos() +
                      message.GetPosition());
          return true;
        }
        if ((drag_mode_ & WB_DRAGMASK) && (style_ & WB_WINDOW_RESIZABLE)) {
          Rect r = GetSavedPosition();
          const Point md = message.GetPosition() - app->GetLeftDownPos();
          if (drag_mode_ & WB_DRAGMODE_LEFT) {
            r.x1 = std::min(r.x1 + md.x, r.x2 - min_size_.x);
          }
          if (drag_mode_ & WB_DRAGMODE_TOP) {
            r.y1 = std::min(r.y1 + md.y, r.y2 - min_size_.y);
          }
          if (drag_mode_ & WB_DRAGMODE_RIGHT) {
            r.x2 = std::max(r.x2 + md.x, r.x1 + min_size_.x);
          }
          if (drag_mode_ & WB_DRAGMODE_BOTTOM) {
            r.y2 = std::max(r.y2 + md.y, r.y1 + min_size_.y);
          }
          SetPosition(r);
          return true;
        }
      }
      return false;

    case WBM_LEFTBUTTONUP:
      if (Widget::MessageProc(message)) return true;
      if (GetMouseCaptureItem() == this) {
        Application* app = GetApplication();
        const uint32_t previous_drag_mode = drag_mode_;
        drag_mode_ = 0;
        if (previous_drag_mode == WB_DRAGMODE_CLOSEBUTTON) {
          if (GetElementPos(WindowElement::WB_WINELEMENT_CLOSE)
                  .Contains(ScreenToClient(message.GetPosition())) &&
              app) {
            app->Send(Message(app, WBM_CLOSE, GetGuid()));
          }
        }

        const bool b = ReleaseCapture();
        if (previous_drag_mode) {
          if (app) {
            app->Send(Message(app, WBM_WINDOWDRAGSTOPPED, GetGuid()));
          }
          return b;
        }
      }
      return false;

    case WBM_CLOSE:
      if (message.GetTarget() == GetGuid()) {
        MarkForDeletion();
      }
      break;

    default:
      break;
  }

  return Widget::MessageProc(message);
}

uint32_t Window::GetDragMode() { return drag_mode_; }

bool Window::ApplyParsedStyle(const ParsedDeclaration& decl,
                              const std::vector<std::string>& pseudo) {
  bool element_target = false;
  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "title" || pseudo[x] == "close" ||
        pseudo[x] == "minimize" || pseudo[x] == "info") {
      element_target = true;
      break;
    }
  }

  Skin* skin = app_ ? app_->GetSkin() : nullptr;
  if (!element_target) {
    if (decl.kind == ParsedDeclKind::kFont) {
      if (const auto it = elements_.find(WindowElement::WB_WINELEMENT_TITLE);
          it != elements_.end()) {
        ApplyParsedDeclaration(it->second, skin, decl, pseudo);
      } else {
        CssPropertyBatch temp;
        if (ApplyParsedDeclaration(temp, skin, decl, pseudo)) {
          elements_.emplace(WindowElement::WB_WINELEMENT_TITLE,
                            std::move(temp));
        }
      }
    }
    return Widget::ApplyParsedStyle(decl, pseudo);
  }

  bool handled = false;
  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "title") {
      handled |= ApplyParsedDeclaration(
          elements_[WindowElement::WB_WINELEMENT_TITLE], skin, decl, pseudo);
    } else if (pseudo[x] == "close") {
      handled |= ApplyParsedDeclaration(
          elements_[WindowElement::WB_WINELEMENT_CLOSE], skin, decl, pseudo);
    } else if (pseudo[x] == "minimize") {
      handled |= ApplyParsedDeclaration(
          elements_[WindowElement::WB_WINELEMENT_MINIMIZE], skin, decl, pseudo);
    } else if (pseudo[x] == "info") {
      handled |= ApplyParsedDeclaration(
          elements_[WindowElement::WB_WINELEMENT_INFO], skin, decl, pseudo);
    }
  }
  return handled;
}

bool Window::ApplyStyle(std::string_view prop, std::string_view value,
                        const std::vector<std::string>& pseudo) {
  bool ElementTarget = false;

  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "title" || pseudo[x] == "close" ||
        pseudo[x] == "minimize" || pseudo[x] == "info") {
      ElementTarget = true;
      break;
    }
  }

  // apply font styling to list item anyway
  if (!ElementTarget) {
    if (const auto it = elements_.find(WindowElement::WB_WINELEMENT_TITLE);
        it != elements_.end()) {
      InterpretFontString(it->second, prop, value, pseudo);
    } else {
      CssPropertyBatch temp;
      if (InterpretFontString(temp, prop, value, pseudo)) {
        elements_.emplace(WindowElement::WB_WINELEMENT_TITLE, std::move(temp));
      }
    }
  }
  if (!ElementTarget) return Widget::ApplyStyle(prop, value, pseudo);

  bool Handled = false;

  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "title") {
      Handled |= elements_[WindowElement::WB_WINELEMENT_TITLE].ApplyStyle(
          this, prop, value, pseudo);
      continue;
    }

    if (pseudo[x] == "close") {
      Handled |= elements_[WindowElement::WB_WINELEMENT_CLOSE].ApplyStyle(
          this, prop, value, pseudo);
      continue;
    }

    if (pseudo[x] == "minimize") {
      Handled |= elements_[WindowElement::WB_WINELEMENT_MINIMIZE].ApplyStyle(
          this, prop, value, pseudo);
      continue;
    }

    if (pseudo[x] == "info") {
      Handled |= elements_[WindowElement::WB_WINELEMENT_INFO].ApplyStyle(
          this, prop, value, pseudo);
      continue;
    }
  }

  return Handled;
}

Widget* Window::Factory(Widget* Root, const xml::XMLNode& node, const Rect& Pos) {
  auto window = Window::Create(Root, Pos);
  if (!window) return nullptr;
  if (node.HasAttribute("title")) window->SetTitle(node.GetAttribute("title"));
  return window;
}

}  // namespace gui
