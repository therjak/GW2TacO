module;

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "src/base/color.h"

module whiteboard;

import :application;
import :button;
import :context_menu;
import :font;
import :style_parser;

using math::Point;
using math::Rect;
using math::Size;

namespace gui {

void ContextMenu::OnDraw(DrawAPI* API) {
  if (!API) return;
  const ItemState i = GetState();
  Font* Font = GetFont(i);
  const auto text_transform = static_cast<TextTransform>(
      GetDisplayDescriptor().GetValue(i, WB_ITEM_TEXTTRANSFORM));

  DrawBackground(API, WB_STATE_NORMAL);

  const Rect Client = GetClientRect();
  const Rect padding =
      GetPositionDescriptor().GetPadding(Client.Size(), Rect(0, 0, 0, 0));

  Point Offset = Point(padding.x1, padding.y1);

  for (int32_t x = 0; x < items_.size(); x++) {
    if (items_[x]->separator_) {
      constexpr int arbitraryValue = 200;

      const Rect padding = separator_elements_.position_descriptor_.GetPadding(
          Size(GetWindowRect().Width(), arbitraryValue), Rect(0, 0, 0, 0));
      Offset.y += padding.y1;

      const int height = separator_elements_.position_descriptor_.GetHeight(
          Size(0, 0), Size(0, 0));

      const Rect separatorRect =
          Rect(GetWindowRect().x1 + padding.x1, Offset.y,
               GetWindowRect().x1 + padding.x2, Offset.y + height);

      const SkinElementId id = separator_elements_.display_descriptor_.GetSkin(
          WB_STATE_NORMAL, WB_ITEM_BACKGROUNDIMAGE);

      // draw separator
      if (id != 0xffffffff) {
        if (Application* app = GetApplication(); app && app->GetSkin()) {
          app->GetSkin()->RenderElement(API, id, separatorRect);
        }
      } else {
        API->DrawRect(separatorRect,
                      GetDisplayDescriptor().GetColor(i, WB_ITEM_BORDERCOLOR));
      }

      Offset.y += height;
      Offset.y += arbitraryValue - padding.y2;
    } else if (Font) {
      // draw entry
      Rect EntryPos = GetItemRect(x);
      EntryPos.x1 += padding.x1;
      EntryPos.x2 -= Client.Width() - padding.x2;

      Color textColor =
          GetDisplayDescriptor().GetColor(WB_STATE_NORMAL, WB_ITEM_FONTCOLOR);

      if (items_[x]->highlighted_) {
        textColor =
            GetDisplayDescriptor().GetColor(WB_STATE_ACTIVE, WB_ITEM_FONTCOLOR);
      }

      // highlight background
      if (MouseOver() && EntryPos.Contains(ScreenToClient(GetMousePos()))) {
        API->DrawRect(EntryPos, GetDisplayDescriptor().GetColor(
                                    WB_STATE_HOVER, WB_ITEM_BACKGROUNDCOLOR));
        textColor =
            GetDisplayDescriptor().GetColor(WB_STATE_HOVER, WB_ITEM_FONTCOLOR);
      }

      Font->Write(API, items_[x]->text_, Offset, textColor, text_transform);

      // draw sub arrow
      if (!items_[x]->children_.empty()) {
        if (GetDisplayDescriptor().GetSkin(i, WB_ITEM_SUBSKIN) != 0xffffffff) {
        } else {
          const int32_t wi = Font->GetWidth(">");
          Font->Write(API, ">",
                      Point(GetWindowRect().x2 - wi - GetBorderSizes().x2 -
                                (Client.x2 - padding.x2),
                            Offset.y),
                      textColor);
        }
      }

      Offset.y += Font->GetLineHeight();
    }
  }

  DrawBorder(API);
}

ContextMenu::ContextMenu(WBGUID trg) : GuiType(), target_(trg) {}

ContextMenu* ContextMenu::GetSubMenu() const {
  if (sub_menu_guid_ == 0 || !GetApplication()) return nullptr;
  Widget* w = GetApplication()->FindItemByGuid(sub_menu_guid_,
                                               GetClassName().c_str());
  return static_cast<ContextMenu*>(w);
}

ContextMenu* ContextMenu::GetParentMenu() const {
  if (parent_menu_guid_ == 0 || !GetApplication()) return nullptr;
  Widget* w = GetApplication()->FindItemByGuid(parent_menu_guid_,
                                               GetClassName().c_str());
  return static_cast<ContextMenu*>(w);
}

ContextMenu::~ContextMenu() {
  if (ContextMenu* parent = GetParentMenu()) {
    parent->sub_menu_guid_ = 0;
    parent->sub_menu_idx_ = -1;
  }
  parent_menu_guid_ = 0;
  if (ContextMenu* sub = GetSubMenu()) {
    sub->parent_menu_guid_ = 0;
  }
  sub_menu_guid_ = 0;
  sub_menu_idx_ = -1;
}

void ContextMenu::ResizeToContentSize() {
  const ItemState i = GetState();
  Font* Font = GetFont(i);
  const auto text_transform = static_cast<TextTransform>(
      GetDisplayDescriptor().GetValue(i, WB_ITEM_TEXTTRANSFORM));

  Size ContentSize = Size(0, 0);

  bool NeedsSubArrow = false;
  for (const auto& item : items_) {
    if (!item->children_.empty()) {
      NeedsSubArrow = true;
    }
  }
  constexpr int arbitraryValue = 0;
  Rect padding = separator_elements_.position_descriptor_.GetPadding(
      Size(0, arbitraryValue), Rect(0, 0, 0, 0));
  const int height = separator_elements_.position_descriptor_.GetHeight(
      Size(0, 0), Size(0, 0));
  const int separatorHeight = padding.y1 + height + arbitraryValue - padding.y2;

  const Rect Client = GetClientRect();
  padding = GetPositionDescriptor().GetPadding(Client.Size(), Rect(0, 0, 0, 0));

  ContentSize.y = padding.y1;

  for (const auto& item : items_) {
    if (item->separator_) {
      ContentSize.y += separatorHeight;
    } else if (Font) {
      int32_t arrowPadding = 0;

      // account for sub arrow
      if (!item->children_.empty()) {
        if (GetDisplayDescriptor().GetSkin(i, WB_ITEM_SUBSKIN) != 0xffffffff) {
        } else {
          arrowPadding = Font->GetWidth(">");
        }
      }

      ContentSize.x = std::max(
          ContentSize.x, padding.x1 + Client.x2 - padding.x2 + arrowPadding +
                             Font->GetWidth(item->text_, true, text_transform));
      ContentSize.y += Font->GetLineHeight();
    }
  }

  ContentSize.y += Client.Size().y - padding.y2;

  const Rect r = GetPosition();
  const Size Size = ContentSize + GetClientWindowSizeDifference();
  SetPosition(Rect(r.TopLeft(), r.TopLeft() + Size));
}

void ContextMenu::ResetStyles() {
  Widget::ResetStyles();
  SetClientPadding(2, 0, 2, 0);
  SetBorderSizes(1, 1, 1, 1);

  GetDisplayDescriptor().SetValue(WB_STATE_NORMAL, WB_ITEM_BACKGROUNDCOLOR,
                                  0xff1b1b1c);
  GetDisplayDescriptor().SetValue(WB_STATE_HOVER, WB_ITEM_BACKGROUNDCOLOR,
                                  0xff434346);

  separator_elements_ = CssPropertyBatch();
  separator_elements_.position_descriptor_.SetValue(
      PositionType::WB_PADDING_TOP, 0, 1);
  separator_elements_.position_descriptor_.SetValue(PositionType::WB_HEIGHT, 0,
                                                    1);
  separator_elements_.position_descriptor_.SetValue(
      PositionType::WB_PADDING_BOTTOM, 0, 1);
}

bool ContextMenu::Initialize(Widget* Parent, const Rect& Position) {
  if (!Widget::Initialize(Parent, Position)) return false;

  ResetStyles();

  SetCapture();
  return true;
}

ContextItem* ContextMenu::AddItem(std::string_view Text, int32_t ID,
                                  bool Highlighted, bool closesContext) {
  items_.emplace_back(std::make_shared<ContextItem>());
  auto& item = items_.back();
  item->text_ = Text;
  item->return_id_ = ID;
  item->highlighted_ = Highlighted;
  item->closes_context_ = closesContext;
  ResizeToContentSize();

  return item.get();
}

void ContextMenu::AddSeparator() {
  items_.emplace_back(std::make_shared<ContextItem>());
  items_.back()->separator_ = true;
}

bool ContextMenu::MessageProc(const Message& message) {
  switch (message.Get()) {
    case WBM_REPOSITION:
      if (message.GetTarget() == GetGuid()) {
        Widget* parent = GetParent();
        if (!parent) return true;
        // push position inside of parent
        Rect p = message.Rectangle();
        const Rect r = parent->GetClientRect();
        if (p.x1 < 0) p += Point(-p.x1, 0);
        if (p.y1 < 0) p += Point(0, -p.y1);
        if (p.x2 > r.x2) p -= Point(p.x2 - r.x2, 0);
        if (p.y2 > r.y2) p -= Point(0, p.y2 - r.y2);
        Message m(GetApplication(), WBM_REPOSITION, message.GetTarget(), p,
                  message.Moved(), message.Resized());
        return Widget::MessageProc(m);
      }
      break;
    case WBM_MOUSEMOVE:
      if (MouseOver()) {
        for (int32_t x = 0; x < items_.size(); x++) {
          if (!items_[x]->separator_) {
            const Rect EntryPos = GetItemRect(x);
            if (EntryPos.Contains(ScreenToClient(message.GetPosition()))) {
              SpawnSubMenu(x);
              return true;
            }
          }
        }
      }
      if (ContextMenu* sub = GetSubMenu()) sub->MessageProc(message);
      return true;

    case WBM_RIGHTBUTTONDOWN:
    case WBM_LEFTBUTTONDOWN:
    case WBM_MIDDLEBUTTONDOWN: {
      ContextMenu* root = GetContextRoot();
      if (root->MarkedForDeletion()) {
        return true;
      }

      // need to close the context menu and resend the click
      if (!root->MouseInContextHierarchy()) {
        Application* app = GetApplication();
        root->MarkForDeletion();
        if (app) {
          app->ReleaseCapture();
          // resend message
          app->Send(message);
        }
        return true;
      }

      root->pushed_ = true;
      if (GetApplication()) {
        GetApplication()->SetCapture(root);
      }
      if (!MouseOver()) {
        if (ContextMenu* sub = GetSubMenu()) sub->MessageProc(message);
      }
      return true;
    }

    case WBM_RIGHTBUTTONUP:
    case WBM_LEFTBUTTONUP:
    case WBM_MIDDLEBUTTONUP: {
      ContextMenu* root = GetContextRoot();
      if (root->MarkedForDeletion() || !root->pushed_) {
        // original click doesn't count
        return true;
      }

      // check if any of the items are clicked on
      for (int32_t x = 0; x < items_.size(); x++) {
        if (!items_[x]->separator_) {
          const Rect EntryPos = GetItemRect(x);
          if (MouseOver() &&
              EntryPos.Contains(ScreenToClient(message.GetPosition()))) {
            root->pushed_ = false;
            if (GetApplication()) {
              GetApplication()->Send(Message(GetApplication(),
                                             WBM_CONTEXTMESSAGE, target_,
                                             items_[x]->return_id_));
            }
            if (items_[x]->closes_context_) {
              Application* app = GetApplication();
              root->MarkForDeletion();
              if (app) {
                app->ReleaseCapture();
              }
            } else if (GetApplication()) {
              GetApplication()->Send(Message(
                  GetApplication(), WBM_REBUILDCONTEXTITEM, target_,
                  Message::menucontext{items_[x]->return_id_, GetGuid()}));
            }

            return true;
          }
        }
      }

      if (root->MouseInContextHierarchy()) {
        if (ContextMenu* sub = GetSubMenu()) {
          sub->MessageProc(message);
        } else {
          root->pushed_ = false;
        }
        return true;
      }

      // check for off item mouse releases
      root->pushed_ = false;
      Application* app = GetApplication();
      root->MarkForDeletion();
      if (app) {
        app->ReleaseCapture();
      }

      return true;
    }

    default:
      break;
  }

  return Widget::MessageProc(message);
}

void ContextMenu::MarkForDeletion() {
  if (ContextMenu* parent = GetParentMenu()) {
    parent->sub_menu_guid_ = 0;
    parent->sub_menu_idx_ = -1;
  }
  parent_menu_guid_ = 0;
  if (ContextMenu* sub = GetSubMenu()) {
    sub->MarkForDeletion();
  }
  sub_menu_guid_ = 0;
  sub_menu_idx_ = -1;
  Widget::MarkForDeletion();
}

void ContextMenu::SpawnSubMenu(int32_t itemidx) {
  if (itemidx < 0 || itemidx >= items_.size()) return;
  if (itemidx == sub_menu_idx_ && GetSubMenu()) {
    return;
  }
  if (ContextMenu* sub = GetSubMenu()) {
    sub->MarkForDeletion();
    sub_menu_guid_ = 0;
    sub_menu_idx_ = -1;
  }
  if (items_[itemidx]->children_.empty()) return;

  const Rect p = GetItemRect(itemidx) + GetPosition().TopLeft();
  const Rect w = GetPosition();

  const Rect newpos = Rect(w.x2 - 1, p.y1, w.x2 + 10, p.y1 + 10);

  Widget* parent = GetParent();
  if (!parent) return;

  // We need to select the parent as we are restricted to draw within the parent
  // rect.
  auto sm = ContextMenu::Create(parent, newpos, target_);
  if (!sm) return;
  sub_menu_guid_ = sm->GetGuid();
  sub_menu_idx_ = itemidx;
  sm->parent_menu_guid_ = GetGuid();
  if (Application* app = GetApplication()) {
    app->ApplyStyle(sm);
    // message control must stay with the root item
    app->SetCapture(GetContextRoot());
  }

  sm->items_ = items_[itemidx]->children_;
  sm->ResizeToContentSize();
}

Rect ContextMenu::GetItemRect(int32_t idx) {
  Point Offset = Point(0, 0);

  constexpr int arbitraryValue = 0;
  Rect padding = separator_elements_.position_descriptor_.GetPadding(
      Size(0, arbitraryValue), Rect(0, 0, 0, 0));
  const int height = separator_elements_.position_descriptor_.GetHeight(
      Size(0, 0), Size(0, 0));
  const int separatorHeight = padding.y1 + height + arbitraryValue - padding.y2;

  const Rect Client = GetClientRect();
  padding = GetPositionDescriptor().GetPadding(Client.Size(), Rect(0, 0, 0, 0));

  Offset.y = padding.y1;

  Font* Font = GetFont(WB_STATE_HOVER);
  for (int32_t x = 0; x < items_.size(); x++) {
    if (items_[x]->separator_) {
      Offset.y += separatorHeight;
    } else if (Font) {
      const Rect EntryPos(GetWindowRect().x1, Offset.y, GetWindowRect().x2,
                          Offset.y + Font->GetLineHeight());
      if (x == idx) return EntryPos;
      Offset.y += Font->GetLineHeight();
    }
  }

  return Rect(0, 0, 0, 0);
}

void ContextMenu::MarkParentForDeletion() {
  if (GetParentMenu()) {
    GetContextRoot()->MarkForDeletion();
  }
}

bool ContextMenu::MouseInContextHierarchy() {
  ContextMenu* sub = GetSubMenu();
  if (!sub) return MouseOver();
  return MouseOver() || sub->MouseInContextHierarchy();
}

ContextMenu* ContextMenu::GetContextRoot() {
  ContextMenu* parent = GetParentMenu();
  if (!parent) return this;
  return parent->GetContextRoot();
}

ContextItem::ContextItem()
    : text_(""),
      return_id_(0),
      separator_(false),
      highlighted_(false),
      closes_context_(false) {}

ContextItem::~ContextItem() = default;

ContextItem* ContextItem::AddItem(std::string_view Text, int32_t ID,
                                  bool Highlighted, bool closesContext) {
  children_.emplace_back(std::make_shared<ContextItem>());
  auto& item = children_.back();
  item->text_ = Text;
  item->return_id_ = ID;
  item->highlighted_ = Highlighted;
  item->closes_context_ = closesContext;
  return item.get();
}

void ContextItem::AddSeparator() {
  children_.emplace_back(std::make_shared<ContextItem>());
  children_.back()->separator_ = true;
}

void ContextItem::SetText(std::string_view text) { text_ = text; }

void ContextItem::SetHighlight(bool highlighted) { highlighted_ = highlighted; }

bool ContextMenu::ApplyParsedStyle(const ParsedDeclaration& decl,
                                   const std::vector<std::string>& pseudo) {
  bool element_target = false;
  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "separator") {
      element_target = true;
      break;
    }
  }

  if (!element_target) {
    return Widget::ApplyParsedStyle(decl, pseudo);
  }

  Skin* skin = app_ ? app_->GetSkin() : nullptr;
  bool handled = false;
  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "separator") {
      handled |= ApplyParsedDeclaration(separator_elements_, skin, decl, pseudo);
    }
  }
  return handled;
}

bool ContextMenu::ApplyStyle(std::string_view prop, std::string_view value,
                             const std::vector<std::string>& pseudo) {
  bool ElementTarget = false;

  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "separator") {
      ElementTarget = true;
      break;
    }
  }

  // apply font styling to list item anyway
  if (!ElementTarget)
    InterpretFontString(GetCSSProperties(), prop, value, pseudo);
  if (!ElementTarget) return Widget::ApplyStyle(prop, value, pseudo);

  bool Handled = false;

  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "separator") {
      Handled |= separator_elements_.ApplyStyle(this, prop, value, pseudo);
      continue;
    }
  }

  return Handled;
}

ContextItem* ContextMenu::GetItem(int32_t ID) {
  for (const auto& item : items_) {
    if (!item->separator_ && item->return_id_ == ID) return item.get();
  }
  return nullptr;
}

}  // namespace gui
