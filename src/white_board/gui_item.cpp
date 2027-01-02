module;
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "src/base/color.h"
#include "src/base/logger.h"
#include "src/base/string_format.h"

module whiteboard;

import :application;
import :context_menu;
import :font;
import :gui_item;
import :style_parser;

using math::Point;
using math::Rect;
using math::Size;

namespace gui {

static std::atomic<WBGUID> WB_GUID_COUNTER{1337};

//////////////////////////////////////////////////////////////////////////
// Display Descriptor

namespace {

bool IsValidVisualComponent(ItemVisualComponent v) {
  return static_cast<size_t>(v) < static_cast<size_t>(WB_ITEM_COUNT);
}

bool IsValidItemState(ItemState s) {
  return static_cast<size_t>(s) < static_cast<size_t>(WB_STATE_COUNT);
}

}  // namespace

Color DisplayState::GetColor(ItemVisualComponent v) {
  if (!IsValidVisualComponent(v)) return Color(0);
  return Color(visuals_[v]);
}

bool DisplayState::IsSet(ItemVisualComponent v) {
  if (!IsValidVisualComponent(v)) return false;
  return visual_set_[v];
}

void DisplayState::SetValue(ItemVisualComponent v, int32_t value) {
  if (!IsValidVisualComponent(v)) return;
  visuals_[v] = value;
  visual_set_[v] = true;
}

SkinElementId DisplayState::GetSkin(ItemVisualComponent v) {
  if (!IsValidVisualComponent(v)) return 0xffffffff;
  return visuals_[v];
}

int32_t DisplayState::GetValue(ItemVisualComponent v) {
  if (!IsValidVisualComponent(v)) return -1;
  return visuals_[v];
}

SkinElementId DisplayProperties::GetSkin(ItemState s, ItemVisualComponent v) {
  if (!IsValidVisualComponent(v)) return 0xffffffff;
  if (IsValidItemState(s) && states_[s].IsSet(v)) {
    return states_[s].GetSkin(v);
  }
  if (states_[WB_STATE_NORMAL].IsSet(v)) {
    return states_[WB_STATE_NORMAL].GetSkin(v);
  }

  return 0xffffffff;
}

Color DisplayProperties::GetColor(ItemState s, ItemVisualComponent v) {
  if (IsValidItemState(s) && states_[s].IsSet(v)) {
    return states_[s].GetColor(v);
  }
  if (states_[WB_STATE_NORMAL].IsSet(v)) {
    return states_[WB_STATE_NORMAL].GetColor(v);
  }

  switch (v) {
    default:
      return Color{0xffffffff};
    case WB_ITEM_BACKGROUNDCOLOR:
      return Color{0};
    case WB_ITEM_FOREGROUNDCOLOR:
      return Color{0};
    case WB_ITEM_BORDERCOLOR:
      return Color{0xff434346};
    case WB_ITEM_FONTCOLOR:
      return Color{0xffffffff};
  }
}

void DisplayProperties::SetValue(ItemState s, ItemVisualComponent v,
                                 int32_t value) {
  if (!IsValidItemState(s) || !IsValidVisualComponent(v)) return;
  states_[s].SetValue(v, value);
}

int32_t DisplayProperties::GetValue(ItemState s, ItemVisualComponent v) {
  if (!IsValidVisualComponent(v)) return -1;
  if (IsValidItemState(s) && states_[s].IsSet(v)) {
    return states_[s].GetValue(v);
  }
  if (states_[WB_STATE_NORMAL].IsSet(v)) {
    return states_[WB_STATE_NORMAL].GetValue(v);
  }
  return -1;
}

CssPropertyBatch::CssPropertyBatch()
    : border_sizes_(0, 0, 0, 0),
      text_align_x_(TextAlignmentX::WBTA_CENTERX),
      text_align_y_(TextAlignmentY::WBTA_CENTERY) {}

Font* CssPropertyBatch::GetFont(Application* app, ItemState State) {
  if (!app) return nullptr;
  if (auto it = fonts_.find(State); it != fonts_.end()) {
    return app->GetFont(it->second);
  }
  if (auto it = fonts_.find(WB_STATE_NORMAL); it != fonts_.end()) {
    return app->GetFont(it->second);
  }
  return app->GetDefaultFont();
}

bool CssPropertyBatch::ApplyStyle(Widget* Owner, std::string_view prop,
                                  std::string_view value,
                                  const std::vector<std::string>& pseudo) {
  if (!Owner) return false;
  Skin* skin =
      Owner->GetApplication() ? Owner->GetApplication()->GetSkin() : nullptr;
  if (InterpretPositionString(*this, prop, value, pseudo)) return true;
  if (InterpretDisplayString(*this, skin, prop, value, pseudo)) return true;
  return false;
}

//////////////////////////////////////////////////////////////////////////
// Widget

namespace {

class DetachedTrashScope {
 public:
  DetachedTrashScope() { ++depth_; }
  DetachedTrashScope(const DetachedTrashScope&) = delete;
  DetachedTrashScope& operator=(const DetachedTrashScope&) = delete;
  DetachedTrashScope(DetachedTrashScope&& other) noexcept
      : active_(other.active_) {
    other.active_ = false;
  }
  DetachedTrashScope& operator=(DetachedTrashScope&&) = delete;

  ~DetachedTrashScope() {
    if (!active_) return;
    if (--depth_ == 0) {
      while (!trash_.empty()) {
        auto batch = std::move(trash_);
        trash_.clear();
      }
    }
  }

  static void DeferOrDestroy(std::unique_ptr<Widget> item) {
    if (depth_ > 0) {
      trash_.push_back(std::move(item));
    }
  }

 private:
  bool active_ = true;
  static inline thread_local int32_t depth_ = 0;
  static inline thread_local std::vector<std::unique_ptr<Widget>> trash_;
};

class ChildSnapshot {
 public:
  explicit ChildSnapshot(
      const std::vector<std::unique_ptr<Widget>>& children) {
    items_.reserve(children.size());
    for (const auto& child : children) {
      items_.push_back(child.get());
    }
  }

  auto begin() const { return items_.begin(); }
  auto end() const { return items_.end(); }
  auto rbegin() const { return items_.rbegin(); }
  auto rend() const { return items_.rend(); }

 private:
  DetachedTrashScope trash_scope_;
  std::vector<Widget*> items_;
};

ChildSnapshot SnapshotChildren(
    const std::vector<std::unique_ptr<Widget>>& children) {
  return ChildSnapshot(children);
}

}  // namespace

void Widget::UpdateScreenRect() {
  const Rect sr = screen_rect_;

  if (parent_) {
    screen_rect_ = position_ + parent_->ClientToScreen(Point(0, 0)) +
                   parent_->content_offset_;
  } else {
    screen_rect_ = position_;
  }

  if (sr != screen_rect_) {
    for (auto& c : children_) {
      c->UpdateScreenRect();
    }
  }
}

ScrollController& Widget::EnsureScrollState() {
  if (!scroll_state_) {
    scroll_state_ = std::make_unique<ScrollController>();
  }
  return *scroll_state_;
}

bool Widget::MessageProc(const Message& message) {
  switch (message.Get()) {
    case WBM_NONE:
      Log_Err("[gui] Message Type 0 Encountered. Message Target is {:d}",
              message.GetTarget());
      return true;

    case WBM_LEFTBUTTONDOWN:
    case WBM_LEFTBUTTONREPEAT:
    case WBM_MOUSEMOVE:
    case WBM_LEFTBUTTONUP:
      return scroll_state_
                 ? scroll_state_->HandleMessage(*this, message, scroll_metrics_)
                 : false;

    case WBM_REPOSITION:
      if (message.GetTarget() == guid_) {
        DetachedTrashScope trash_scope;
        ApplyPosition(message.Rectangle());
        if (message.Moved()) OnMove(message.Rectangle().TopLeft());
        if (message.Resized()) {
          OnResize(message.Rectangle().Size());
        }
        const Size client_size = GetClientRect().Size();
        for (Widget* c : SnapshotChildren(children_)) {
          if (MarkedForDeletion()) break;
          if (c->MarkedForDeletion()) continue;
          c->CalculateWindowPosition(client_size);
        }

        return true;
      }
      return false;
      break;

      // case WBM_FOCUSLOST:
      //   if (message.GetTarget() == Guid) {
      //     if (Parent) Parent->child_in_focus_ = NULL;
      //     return true;
      //   }
      //   return false;

    case WBM_HIDE:
      if (message.GetTarget() == guid_) {
        hidden_ = true;
        return true;
      }
      return false;
      break;

    case WBM_UNHIDE:
      if (message.GetTarget() == guid_) {
        hidden_ = false;
        return true;
      }
      return false;
      break;

    case WBM_CONTENTOFFSETCHANGE:
      if (message.GetTarget() == GetGuid()) {
        ChangeContentOffset(message.GetPosition());
        return true;
      }
      break;

    default:
      return false;
  }

  return false;
}

void Widget::DrawBackgroundItem(DrawAPI* API, DisplayProperties& Descriptor,
                                const Rect& Pos, ItemState i,
                                ItemVisualComponent v) {
  if (!API) return;
  Color bck = Descriptor.GetColor(i, WB_ITEM_BACKGROUNDCOLOR);
  if (bck.A()) {
    // API->SetCropRect(ClientToScreen(Pos));
    API->DrawRect(Pos, Descriptor.GetColor(i, WB_ITEM_BACKGROUNDCOLOR));
  }

  const SkinElementId id = Descriptor.GetSkin(i, v);

  if (id != 0xffffffff) {
    if (!app_ || !app_->GetSkin()) return;
    if (id & 0x80000000) {
      // skin element
      SkinElement* e = app_->GetSkin()->GetElement(id);
      if (e) {
        const int32_t raw_align_x =
            Descriptor.GetValue(i, WB_ITEM_BACKGROUNDALIGNMENT_X);
        const int32_t raw_align_y =
            Descriptor.GetValue(i, WB_ITEM_BACKGROUNDALIGNMENT_Y);
        const Alignment AlignX = raw_align_x >= 0
                                     ? static_cast<Alignment>(raw_align_x)
                                     : Alignment::LEFT;
        const Alignment AlignY = raw_align_y >= 0
                                     ? static_cast<Alignment>(raw_align_y)
                                     : Alignment::TOP;
        const Size elementsize = e->GetElementSize(API);
        Point offset = Point(0, 0);
        Size size = Pos.Size();

        if (e->GetBehavior(0) ==
            SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT) {
          if (AlignX == Alignment::RIGHT) {
            offset.x = Pos.Width() - elementsize.x;
          }
          if (AlignX == Alignment::CENTER) {
            offset.x = (Pos.Width() - elementsize.x) / 2;
          }
          size.x = elementsize.x;
        }

        if (e->GetBehavior(1) ==
            SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT) {
          if (AlignY == Alignment::BOTTOM) {
            offset.y = Pos.Height() - elementsize.y;
          }
          if (AlignY == Alignment::MIDDLE) {
            offset.y = (Pos.Height() - elementsize.y) / 2;
          }
          size.y = elementsize.y;
        }

        const Rect DisplayRect =
            Rect(Pos.TopLeft() + offset, Pos.TopLeft() + offset + size);

        app_->GetSkin()->RenderElement(API, id, DisplayRect);
      }
    } else {
      // mosaic
      app_->GetSkin()->RenderElement(API, id, Pos);
    }
    return;
  }
}

void Widget::DrawBackground(DrawAPI* API, ItemState State) {
  DrawBackground(API, GetWindowRect(), State, css_properties_);
}

void Widget::DrawBackground(DrawAPI* API) { DrawBackground(API, GetState()); }

void Widget::DrawBackground(DrawAPI* API, const Rect& rect, ItemState State,
                            CssPropertyBatch& cssProps) {
  DrawBackgroundItem(API, cssProps.display_descriptor_, rect, State);
}

void Widget::DrawBorder(DrawAPI* API) {
  DrawBorder(API, GetWindowRect(), css_properties_);
}

void Widget::DrawBorder(DrawAPI* API, const Rect& r,
                        CssPropertyBatch& cssProps) {
  if (!API) return;
  const Rect crop = API->GetCropRect();

  const Color color =
      cssProps.display_descriptor_.GetColor(GetState(), WB_ITEM_BORDERCOLOR);

  API->SetCropRect(ClientToScreen(r));

  if (cssProps.border_sizes_.x1 > 0) {
    API->DrawRect(
        Rect(r.TopLeft(), r.BottomLeft() + Point(cssProps.border_sizes_.x1, 0)),
        color);
  }
  if (cssProps.border_sizes_.y1 > 0) {
    API->DrawRect(
        Rect(r.TopLeft(), r.TopRight() + Point(0, cssProps.border_sizes_.y1)),
        color);
  }
  if (cssProps.border_sizes_.x2 > 0) {
    API->DrawRect(Rect(r.TopRight() - Point(cssProps.border_sizes_.x2, 0),
                       r.BottomRight()),
                  color);
  }
  if (cssProps.border_sizes_.y2 > 0) {
    API->DrawRect(Rect(r.BottomLeft() - Point(0, cssProps.border_sizes_.y2),
                       r.BottomRight()),
                  color);
  }

  API->SetCropRect(crop);
}

void Widget::OnDraw(DrawAPI* API) {
  DrawBackground(API);
  DrawBorder(API);
}

void Widget::OnPostDraw(DrawAPI* API) {}

void Widget::OnCaptureLost() {
  if (scroll_state_) {
    scroll_state_->ClearDrag();
  }
}

int32_t Widget::GetScrollbarStep() { return 1; }

void Widget::OnMove(const Point& p) {}

void Widget::OnResize(const Size& s) {}

void Widget::OnMouseEnter() {
  // Log_Dbg("Mouse Entered Item {:d}",GetGuid());
}

void Widget::OnMouseLeave() {
  // Log_Dbg("Mouse Left Item {:d}",GetGuid());
}

void Widget::CalculateClientPosition() {
  const Point p = ClientToScreen(Point(0, 0));
  const Rect prev_client_rect = client_rect_;

  client_rect_ = GetPositionDescriptor().GetPadding(GetWindowRect().Size(),
                                                    GetBorderSizes());

  if (scroll_state_) {
    const bool visibility_changed = scroll_state_->RecalculateClientRect(
        &client_rect_, scroll_metrics_.size);

    if (app_ && visibility_changed && client_rect_ != prev_client_rect) {
      app_->Send(Message(app_, WBM_CLIENTAREACHANGED, GetGuid()));
    }
  }

  if (screen_rect_.Width() < 0) {
    UpdateScreenRect();
  }
  if (p != ClientToScreen(Point(0, 0))) {
    // Update all child items for the new client origin.
    for (auto& c : children_) {
      c->UpdateScreenRect();
    }
  }
}

void Widget::CalculateWindowPosition(const Size& s) {
  SetPosition(GetPositionDescriptor().GetPosition(s, stored_content_size_,
                                                  GetPosition()));
}

void Widget::MarkLayoutDirty() {
  layout_dirty_ = true;
  for (Widget* p = parent_; p; p = p->parent_) {
    if (p->subtree_layout_dirty_) break;
    p->subtree_layout_dirty_ = true;
  }
}

void LayoutWidgetTree(Widget* root) {
  if (!root || !root->IsLayoutDirty()) return;

  Application* hover_app = nullptr;

  auto layout_node = [&](this auto&& self, Widget* node,
                         bool parent_origin_changed) -> void {
    if (!node || node->MarkedForDeletion()) return;
    if (!node->layout_dirty_ && !node->subtree_layout_dirty_ &&
        !parent_origin_changed) {
      return;
    }

    const bool self_dirty = node->layout_dirty_;
    node->layout_dirty_ = false;
    node->subtree_layout_dirty_ = false;

    const Point prev_client_origin = node->ClientToScreen(Point(0, 0));
    const Rect prev_screen_rect = node->screen_rect_;

    if (self_dirty) {
      node->CalculateClientPosition();
    }

    if (self_dirty || parent_origin_changed) {
      if (node->parent_) {
        node->screen_rect_ = node->position_ +
                             node->parent_->ClientToScreen(Point(0, 0)) +
                             node->parent_->content_offset_;
      } else {
        node->screen_rect_ = node->position_;
      }
    }

    if (node->app_ && prev_screen_rect != node->screen_rect_) {
      const Point mouse_pos = node->GetMousePos();
      if (prev_screen_rect.Contains(mouse_pos) !=
          node->screen_rect_.Contains(mouse_pos)) {
        hover_app = node->app_;
      }
    }

    const bool child_origin_changed =
        prev_client_origin != node->ClientToScreen(Point(0, 0));

    for (Widget* c : SnapshotChildren(node->children_)) {
      if (node->MarkedForDeletion()) break;
      if (c->MarkedForDeletion()) continue;
      self(c, child_origin_changed);
    }
  };

  layout_node(root, false);
  if (hover_app) {
    hover_app->RequestHoverUpdate();
  }
}

void RenderWidgetTree(Widget* root, DrawAPI* api) {
  if (!root || !api) return;

  DetachedTrashScope trash_scope;
  ScopedDrawState root_guard(api);
  api->SetOffset(root->GetScreenRect().TopLeft());
  api->SetParentCropRect(root->GetScreenRect());
  api->SetCropRect(root->GetScreenRect());

  auto render_node = [&](this auto&& self, Widget* node) -> void {
    if (!node || node->hidden_ || node->MarkedForDeletion()) return;

    ScopedDrawState node_guard(api);
    api->SetParentCropRect(api->GetCropRect());
    api->SetCropRect(node->screen_rect_);
    api->SetOffset(node->ClientToScreen(Point(0, 0)));

    node->ApplyOpacity(api);
    node->OnDraw(api);

    if (node->scroll_state_ && node->scroll_state_->AnyVisible()) {
      api->SetCropRect(node->screen_rect_);
      node->scroll_state_->Draw(*node, api, node->scroll_metrics_);
    }

    // Crop children to client rect.
    api->SetCropRect(node->ClientToScreen(node->GetClientRect()));

    for (Widget* c : SnapshotChildren(node->children_)) {
      if (node->MarkedForDeletion()) break;
      if (c->MarkedForDeletion()) continue;
      self(c);
    }

    node->OnPostDraw(api);
  };

  render_node(root);
}

void Widget::ApplyPosition(const Rect& Pos) {
  const Rect r = GetScreenRect();

  position_ = Pos;
  CalculateClientPosition();
  UpdateScreenRect();
  layout_dirty_ = false;

  const Rect r2 = GetScreenRect();

  if (app_ && r.Contains(GetMousePos()) != r2.Contains(GetMousePos())) {
    app_->RequestHoverUpdate();
  }
}

bool Widget::Focusable() const { return true; }

Widget* Widget::GetChildInFocus() {
  Widget* fi = GetFocusItem();
  while (fi) {
    if (fi->parent_ == this) return fi;
    fi = fi->parent_;
  }
  return nullptr;
}

Widget* Widget::SetCapture() { return app_ ? app_->SetCapture(this) : nullptr; }

bool Widget::ReleaseCapture() const {
  return app_ ? app_->ReleaseCapture() : false;
}

bool Widget::IsMouseTransparent(const Point& ClientSpacePoint,
                                MessageType message_type) {
  if (force_mouse_transparent_) return true;
  if (hidden_) return true;
  return false;
}

bool Widget::FindItemInParentTree(const Widget* Item) {
  Widget* i = this;
  while (i) {
    if (i == Item) return true;
    i = i->parent_;
  }
  return false;
}

Widget* Widget::GetItemUnderMouse(const Point& Pos, const Rect& CropRect,
                                  MessageType message_type) {
  Rect LocalCropRect = CropRect;
  LocalCropRect = LocalCropRect | screen_rect_;

  if (hidden_ || !LocalCropRect.Contains(Pos)) {
    return nullptr;
  }

  LocalCropRect = LocalCropRect | ClientToScreen(GetClientRect());

  const ChildSnapshot children_snapshot = SnapshotChildren(children_);
  for (auto it = children_snapshot.rbegin(); it != children_snapshot.rend();
       ++it) {
    if (MarkedForDeletion()) return nullptr;
    Widget* child = *it;
    if (child->MarkedForDeletion()) continue;
    Widget* Res = child->GetItemUnderMouse(Pos, LocalCropRect, message_type);
    if (Res) return Res;
  }

  if (MarkedForDeletion() ||
      IsMouseTransparent(ScreenToClient(Pos), message_type) ||
      MarkedForDeletion()) {
    return nullptr;
  }

  return this;
}

void Widget::CollectInputRects(const Rect& crop_rect,
                               std::vector<Rect>& out_rects,
                               bool include_self) {
  if (hidden_) return;

  Rect local_crop_rect = crop_rect | screen_rect_;
  if (local_crop_rect.Width() <= 0 || local_crop_rect.Height() <= 0) {
    return;
  }

  if (include_self && !IsMouseTransparent(Point(0, 0), WBM_LEFTBUTTONDOWN) &&
      CapturesInputRegion()) {
    out_rects.push_back(local_crop_rect);
    return;
  }

  Rect child_crop_rect = local_crop_rect | ClientToScreen(GetClientRect());
  if (child_crop_rect.Width() <= 0 || child_crop_rect.Height() <= 0) {
    return;
  }

  for (Widget* child : SnapshotChildren(children_)) {
    if (MarkedForDeletion()) break;
    if (child->MarkedForDeletion()) continue;
    child->CollectInputRects(child_crop_rect, out_rects, true);
  }
}

void Widget::SetChildAsTopmost(int32_t Index) {
  if (Index < 0 || static_cast<size_t>(Index) >= children_.size()) return;
  auto it = children_.begin() + Index;
  std::rotate(it, it + 1, children_.end());
}

void Widget::SetChildAsBottommost(int32_t Index) {
  if (Index < 0 || static_cast<size_t>(Index) >= children_.size()) return;
  auto it = children_.begin() + Index;
  std::rotate(children_.begin(), it, it + 1);
}

void Widget::SetTopmost() {
  if (!GetParent()) return;
  const int32_t x = GetParent()->GetChildIndex(this);
  if (x < 0) return;
  parent_->SetChildAsTopmost(x);
}

void Widget::SetBottommost() {
  if (!GetParent()) return;
  const int32_t x = GetParent()->GetChildIndex(this);
  if (x < 0) return;
  parent_->SetChildAsBottommost(x);
}

Widget::Widget()
    : guid_(WB_GUID_COUNTER.fetch_add(1, std::memory_order_relaxed)),
      content_offset_(0, 0),
      hidden_(false),
      disabled_(false),
      data_(nullptr) {}

Widget::~Widget() {
  // Make sure Children is empty before we delete them, as they try to
  // unregister themselfes.
  std::vector<std::unique_ptr<Widget>> c;
  std::swap(c, children_);

  if (parent_) {
    auto& pc = parent_->children_;
    auto it = std::find_if(
        pc.begin(), pc.end(),
        [this](const std::unique_ptr<Widget>& i) { return i.get() == this; });
    if (it != pc.end()) {
      // Disarm the owning unique_ptr before erasing so erasing the slot does
      // not recursively invoke ~Widget() on this.
      (void)it->release();
      pc.erase(it);
    }
  }

  if (app_) {
    app_->UnRegisterItem(this);
  }

  for (auto& child : c) {
    if (child) {
      child->parent_ = nullptr;
    }
  }
  c.clear();
}

void Widget::AddChild(std::unique_ptr<Widget>&& Item) {
  if (!Item) return;
  Item->parent_ = this;
  if (marked_for_deletion_.load(std::memory_order_acquire)) {
    Item->MarkSubtreeForDeletion();
  }
  Widget* added = Item.get();
  children_.emplace_back(std::move(Item));
  added->MarkLayoutDirty();
}

void Widget::RemoveChild(const Widget* Item) {
  if (!Item) return;
  auto it = std::find_if(
      children_.begin(), children_.end(),
      [Item](const std::unique_ptr<Widget>& si) { return si.get() == Item; });
  if (it != children_.end()) {
    std::unique_ptr<Widget> item;
    std::swap(item, *it);
    item->parent_ = nullptr;
    children_.erase(it);
    MarkLayoutDirty();
    if (Application* app = app_) {
      app->UnRegisterSubtree(item.get(), this);
      app->AddToTrash(std::move(item));
    } else {
      item->MarkSubtreeForDeletion();
      DetachedTrashScope::DeferOrDestroy(std::move(item));
    }
  }
}

int32_t Widget::GetChildIndex(Widget* Item) {
  auto it = std::find_if(
      children_.begin(), children_.end(),
      [Item](std::unique_ptr<Widget>& i) { return i.get() == Item; });
  if (it == children_.end()) {
    return -1;
  }
  return std::distance(children_.begin(), it);
}

bool Widget::Initialize(Widget* parent, const Rect& position) {
  parent_ = parent;
  stored_content_size_ = position.Size();

  SetBorderSizes(0, 0, 0, 0);

  if (parent_) {
    app_ = parent_->GetApplication();
    if (app_) app_->RegisterItem(this);
  }

  ApplyPosition(position);

  return true;
}

Rect Widget::GetClientRect() const {
  return Rect(0, 0, client_rect_.Width(), client_rect_.Height());
}

Rect Widget::GetWindowRect() const {
  return position_ - (position_.TopLeft() + client_rect_.TopLeft());
}

Rect Widget::GetScreenRect() const { return screen_rect_; }

Point Widget::ClientToScreen(const Point& p) const {
  return screen_rect_.TopLeft() + client_rect_.TopLeft() + p;
}

Rect Widget::ClientToScreen(const Rect& p) const {
  return p + screen_rect_.TopLeft() + client_rect_.TopLeft();
}

Point Widget::ScreenToClient(const Point& p) const {
  return p - screen_rect_.TopLeft() - client_rect_.TopLeft();
}

Rect Widget::ScreenToClient(const Rect& p) const {
  return p - screen_rect_.TopLeft() - client_rect_.TopLeft();
}

Message Widget::BuildPositionMessage(const Rect& Pos) const {
  const bool moved = Pos.x1 != position_.x1 || Pos.y1 != position_.y1;
  const bool resized =
      Pos.Width() != position_.Width() || Pos.Height() != position_.Height();
  return Message(app_, WBM_REPOSITION, guid_, Pos, moved, resized);
}

Message Widget::BuildPositionMessage(const Rect& Pos, bool resized) const {
  const bool moved = Pos.x1 != position_.x1 || Pos.y1 != position_.y1;
  return Message(app_, WBM_REPOSITION, guid_, Pos, moved, resized);
}

void Widget::SetPosition(const Rect& Pos) {
  if (!app_) return;
  const Message m = BuildPositionMessage(Pos);
  app_->Send(m);
}

void Widget::SetClientPadding(int32_t left, int32_t top, int32_t right,
                              int32_t bottom) {
  if (left != WBMarginKeep) {
    GetPositionDescriptor().SetValue(PositionType::WB_PADDING_LEFT, 0,
                                     static_cast<float>(left));
  }
  if (right != WBMarginKeep) {
    GetPositionDescriptor().SetValue(PositionType::WB_PADDING_RIGHT, 0,
                                     static_cast<float>(right));
  }
  if (top != WBMarginKeep) {
    GetPositionDescriptor().SetValue(PositionType::WB_PADDING_TOP, 0,
                                     static_cast<float>(top));
  }
  if (bottom != WBMarginKeep) {
    GetPositionDescriptor().SetValue(PositionType::WB_PADDING_BOTTOM, 0,
                                     static_cast<float>(bottom));
  }

  CalculateClientPosition();
}

bool Widget::IsWidthSet() const { return GetPositionDescriptor().IsWidthSet(); }

bool Widget::IsHeightSet() const {
  return GetPositionDescriptor().IsHeightSet();
}

int32_t Widget::GetCalculatedWidth(Size ParentSize) const {
  return GetPositionDescriptor().GetWidth(ParentSize, stored_content_size_);
}

int32_t Widget::GetCalculatedHeight(Size ParentSize) const {
  return GetPositionDescriptor().GetHeight(ParentSize, stored_content_size_);
}

Rect Widget::GetPosition() const { return position_; }

bool Widget::InFocus() const {
  if (!parent_) return true;

  const Widget* fi = GetFocusItem();
  while (fi) {
    if (fi == this) return true;
    fi = fi->parent_;
  }
  return false;
}

bool Widget::InLocalFocus() const { return InFocus(); }

void Widget::SetFocus() {
  if (!app_) return;
  const Widget* fi = app_->GetFocusItem();
  app_->SetFocusedItem(this);

  if (fi != this) {
    if (fi) app_->Send(Message(app_, WBM_FOCUSLOST, fi->GetGuid()));
    app_->Send(Message(app_, WBM_FOCUSGAINED, GetGuid()));
  }
}

void Widget::ClearFocus() {
  if (!app_) return;
  const Widget* prev_focus = app_->GetFocusItem();
  const bool was_in_focus = InFocus();
  if (!was_in_focus) return;

  app_->SetFocusedItem(parent_);

  if (prev_focus && prev_focus != this) {
    app_->Send(Message(app_, WBM_FOCUSLOST, prev_focus->GetGuid()));
  }
  app_->Send(Message(app_, WBM_FOCUSLOST, GetGuid()));
}

bool Widget::MouseOver() const {
  const Widget* mi = GetMouseItem();
  while (mi) {
    if (mi == this) return true;
    mi = mi->parent_;
  }
  return false;
}

void Widget::SavePosition() { stored_position_ = position_; }

Rect Widget::GetSavedPosition() const { return stored_position_; }

void Widget::SetSavedPosition(const Rect& savedPos) {
  stored_position_ = savedPos;
}

uint32_t Widget::NumChildren() const { return children_.size(); }

Widget* Widget::GetChild(uint32_t idx) {
  return idx < children_.size() ? children_[idx].get() : nullptr;
}

Size Widget::GetContentSize() { return GetClientRect().Size(); }

void Widget::Hide(bool Hide) {
  if (!app_) return;
  app_->Send(Message(app_, Hide ? WBM_HIDE : WBM_UNHIDE, GetGuid()));
}

bool Widget::IsHidden() { return hidden_; }

void Widget::SetData(void* data) { data_ = data; }

void* Widget::GetData() { return data_; }

void Widget::MarkForDeletion() {
  if (parent_) {
    parent_->RemoveChild(this);
  }
}

ContextMenu* Widget::OpenContextMenu(Point pos) {
  if (!app_) return nullptr;
  auto ctx =
      ContextMenu::Create(GetRoot(), Rect(pos, pos + Point(10, 10)), GetGuid());
  app_->ApplyStyle(ctx);
  return ctx;
}

void Widget::ScrollbardisplayHelperFunct(const ScrollbarParams& s, int32_t* a1,
                                         int32_t* a2, int32_t* thumbsize,
                                         int32_t* thumbpos) {
  ScrollController::ComputeThumb(s, scroll_metrics_, a1, a2, thumbsize,
                                 thumbpos);
}

int32_t Widget::CalculateScrollbarMovement(const ScrollbarParams& s,
                                           int32_t scrollbarsize,
                                           int32_t delta) {
  return ScrollController::CalculateMovement(s, scroll_metrics_, scrollbarsize,
                                             delta);
}

bool Widget::GetHScrollbarRectangles(Rect* button1, Rect* Scrollup, Rect* Thumb,
                                     Rect* Scrolldown, Rect* button2) {
  if (!scroll_state_ || !button1 || !Scrollup || !Thumb || !Scrolldown ||
      !button2) {
    return false;
  }
  ScrollbarRects rects;
  if (!scroll_state_->GetHRects(GetClientRect(), scroll_metrics_, &rects)) {
    return false;
  }
  *button1 = rects.button1;
  *Scrollup = rects.scroll_up;
  *Thumb = rects.thumb;
  *Scrolldown = rects.scroll_down;
  *button2 = rects.button2;
  return true;
}

bool Widget::GetVScrollbarRectangles(Rect* button1, Rect* Scrollup, Rect* Thumb,
                                     Rect* Scrolldown, Rect* button2) {
  if (!scroll_state_ || !button1 || !Scrollup || !Thumb || !Scrolldown ||
      !button2) {
    return false;
  }
  ScrollbarRects rects;
  if (!scroll_state_->GetVRects(GetClientRect(), scroll_metrics_, &rects)) {
    return false;
  }
  *button1 = rects.button1;
  *Scrollup = rects.scroll_up;
  *Thumb = rects.thumb;
  *Scrolldown = rects.scroll_down;
  *button2 = rects.button2;
  return true;
}

bool Widget::ScrollbarDragged() {
  return scroll_state_ && scroll_state_->IsDragged();
}

void Widget::AdjustClientAreaToFitScrollbars() {
  if (!scroll_state_) return;
  if (scroll_state_->AdjustClientRect(&client_rect_, scroll_metrics_.size) &&
      app_) {
    app_->Send(Message(app_, WBM_CLIENTAREACHANGED, GetGuid()));
  }
}

void Widget::EnableHScrollbar(bool Enabled, bool Dynamic) {
  if (!Enabled && !scroll_state_) return;
  ScrollState& state = EnsureScrollState();
  state.horizontal.enabled_ = Enabled;
  state.horizontal.dynamic_ = Dynamic;
  AdjustClientAreaToFitScrollbars();
}

void Widget::EnableVScrollbar(bool Enabled, bool Dynamic) {
  if (!Enabled && !scroll_state_) return;
  ScrollState& state = EnsureScrollState();
  state.vertical.enabled_ = Enabled;
  state.vertical.dynamic_ = Dynamic;
  AdjustClientAreaToFitScrollbars();
}

bool Widget::IsHScrollbarEnabled() {
  return scroll_state_ && scroll_state_->horizontal.enabled_;
}

bool Widget::IsVScrollbarEnabled() {
  return scroll_state_ && scroll_state_->vertical.enabled_;
}

void Widget::SetHScrollbarParameters(int32_t MinScroll, int32_t MaxScroll,
                                     int32_t ViewSize) {
  ScrollState& state = EnsureScrollState();
  const bool Changed = state.horizontal.min_scroll_ != MinScroll ||
                       state.horizontal.max_scroll_ != MaxScroll ||
                       state.horizontal.view_size_ != ViewSize;
  state.horizontal.min_scroll_ = MinScroll;
  state.horizontal.max_scroll_ = MaxScroll;
  state.horizontal.view_size_ = ViewSize;
  if (Changed) CalculateClientPosition();
}

void Widget::SetVScrollbarParameters(int32_t MinScroll, int32_t MaxScroll,
                                     int32_t ViewSize) {
  ScrollState& state = EnsureScrollState();
  const bool Changed = state.vertical.min_scroll_ != MinScroll ||
                       state.vertical.max_scroll_ != MaxScroll ||
                       state.vertical.view_size_ != ViewSize;
  state.vertical.min_scroll_ = MinScroll;
  state.vertical.max_scroll_ = MaxScroll;
  state.vertical.view_size_ = ViewSize;
  if (Changed) CalculateClientPosition();
}

void Widget::GetHScrollbarParameters(int32_t* MinScroll, int32_t* MaxScroll,
                                     int32_t* ViewSize) {
  if (!scroll_state_) {
    if (MinScroll) *MinScroll = 0;
    if (MaxScroll) *MaxScroll = 0;
    if (ViewSize) *ViewSize = 0;
    return;
  }
  if (MinScroll) *MinScroll = scroll_state_->horizontal.min_scroll_;
  if (MaxScroll) *MaxScroll = scroll_state_->horizontal.max_scroll_;
  if (ViewSize) *ViewSize = scroll_state_->horizontal.view_size_;
}

void Widget::GetVScrollbarParameters(int32_t* MinScroll, int32_t* MaxScroll,
                                     int32_t* ViewSize) {
  if (!scroll_state_) {
    if (MinScroll) *MinScroll = 0;
    if (MaxScroll) *MaxScroll = 0;
    if (ViewSize) *ViewSize = 0;
    return;
  }
  if (MinScroll) *MinScroll = scroll_state_->vertical.min_scroll_;
  if (MaxScroll) *MaxScroll = scroll_state_->vertical.max_scroll_;
  if (ViewSize) *ViewSize = scroll_state_->vertical.view_size_;
}

void Widget::SetHScrollbarPos(int32_t ScrollPos, bool Clamp) {
  ScrollState& state = EnsureScrollState();
  int32_t sc = ScrollPos;
  if (Clamp) {
    sc = std::max(
        state.horizontal.min_scroll_,
        std::min(sc, state.horizontal.max_scroll_ - state.horizontal.view_size_));
  }
  if (sc != state.horizontal.scroll_pos_) {
    state.horizontal.scroll_pos_ = sc;
    if (app_) app_->Send(Message(app_, WBM_HSCROLL, GetGuid(), sc));
    CalculateClientPosition();
  }
}

void Widget::SetVScrollbarPos(int32_t ScrollPos, bool Clamp) {
  ScrollState& state = EnsureScrollState();
  int32_t sc = ScrollPos;
  if (Clamp) {
    sc = std::max(
        state.vertical.min_scroll_,
        std::min(sc, state.vertical.max_scroll_ - state.vertical.view_size_));
  }
  if (sc != state.vertical.scroll_pos_) {
    state.vertical.scroll_pos_ = sc;
    if (app_) app_->Send(Message(app_, WBM_VSCROLL, GetGuid(), sc));
    CalculateClientPosition();
  }
}

void Widget::ApplyRelativePosition() {
  if (parent_) {
    SetPosition(GetPositionDescriptor().GetPosition(
        parent_->GetClientRect().Size(), stored_content_size_, GetPosition()));
  }
}

bool Widget::ApplyParsedStyle(const ParsedDeclaration& decl,
                              const std::vector<std::string>& pseudo) {
  if (decl.kind == ParsedDeclKind::kUnparsed) {
    return ApplyStyle(decl.name, decl.value, pseudo);
  }
  Skin* skin = app_ ? app_->GetSkin() : nullptr;
  if (ApplyParsedDeclaration(css_properties_, skin, decl, pseudo)) {
    if (decl.kind == ParsedDeclKind::kPosition) {
      CalculateClientPosition();
    }
    ContentChanged();
    return true;
  }
  return false;
}

bool Widget::ApplyStyle(std::string_view prop, std::string_view value,
                        const std::vector<std::string>& pseudo) {
  if (InterpretPositionString(css_properties_, prop, value, pseudo)) {
    CalculateClientPosition();
    ContentChanged();
    return true;
  }
  Skin* skin = app_ ? app_->GetSkin() : nullptr;
  if (InterpretDisplayString(css_properties_, skin, prop, value, pseudo)) {
    ContentChanged();
    return true;
  }

  if (HasNonNormalStatePseudo(pseudo) || HasUnknownPseudo(pseudo)) {
    return false;
  }

  if (prop == "visibility") {
    if (value == "hidden") {
      hidden_ = true;
      return true;
    }
    if (value == "visible") {
      hidden_ = false;
      return true;
    }
    Log_Warn("[guiitem] Item style error: invalid visibility value '{:s}'",
             value);
    return true;
  }

  if (prop == "overflow") {
    if (value == "hidden") {
      EnableHScrollbar(false, false);
      EnableVScrollbar(false, false);
      return true;
    }

    if (value == "auto") {
      EnableHScrollbar(true, true);
      EnableVScrollbar(true, true);
      return true;
    }

    if (value == "scroll") {
      EnableHScrollbar(true, false);
      EnableVScrollbar(true, false);
      return true;
    }
  }

  if (prop == "overflow-x") {
    if (value == "hidden") {
      EnableHScrollbar(false, false);
      return true;
    }

    if (value == "auto") {
      EnableHScrollbar(true, true);
      return true;
    }

    if (value == "scroll") {
      EnableHScrollbar(true, false);
      return true;
    }
  }

  if (prop == "overflow-y") {
    if (value == "hidden") {
      EnableVScrollbar(false, false);
      return true;
    }

    if (value == "auto") {
      EnableVScrollbar(true, true);
      return true;
    }

    if (value == "scroll") {
      EnableVScrollbar(true, false);
      return true;
    }
  }

  // quick check for scrollbar related stuff
  if (prop.starts_with("scrollbar-")) {
    int32_t dw = 0;

    if (prop == "scrollbar-size") {
      if (ScanPXValue(value, &dw, prop) && dw >= 0) {
        if (scroll_metrics_.size != dw) {
          scroll_metrics_.size = dw;
          if (ScrollbarsEnabled()) CalculateClientPosition();
        }
      }
      return true;
    }

    if (prop == "scrollbar-button-size") {
      if (ScanPXValue(value, &dw, prop) && dw >= 0) {
        scroll_metrics_.button_size = dw;
      }
      return true;
    }

    if (prop == "scrollbar-thumb-minimum-size") {
      if (ScanPXValue(value, &dw, prop) && dw >= 0) {
        scroll_metrics_.thumb_min_size = dw;
      }
      return true;
    }
  }

  return false;
}

Widget* Widget::GetRoot() { return app_ ? app_->GetRoot() : nullptr; }
const Widget* Widget::GetRoot() const { return app_ ? app_->GetRoot() : nullptr; }
Widget* Widget::GetFocusItem() { return app_ ? app_->GetFocusItem() : nullptr; }
const Widget* Widget::GetFocusItem() const {
  return app_ ? app_->GetFocusItem() : nullptr;
}

Widget* Widget::FindChildByID(std::string_view value, std::string_view type) {
  Widget* i = ChildSearcherFunct(value, type);
  return i;
}

Widget* Widget::FindParentByID(std::string_view value,
                               std::string_view type) const {
  Widget* i = GetParent();
  while (i) {
    if (i->GetID() == value) {
      if (type.empty()) return i;
      if (i->InstanceOf(type)) return i;
    }
    i = i->GetParent();
  }
  return nullptr;
}

Widget* Widget::ChildSearcherFunct(std::string_view value,
                                   std::string_view type) {
  if (GetID() == value) {
    if (type.empty()) {
      return this;
    }
    if (InstanceOf(type)) {
      return this;
    }
  }

  for (auto& c : children_) {
    Widget* i = c->ChildSearcherFunct(value, type);
    if (i) {
      return i;
    }
  }

  return nullptr;
}

void Widget::ApplyStyleDeclarations(std::string_view String) {
  if (!app_) return;
  app_->style_manager_.ApplyStylesFromDeclarations(this, String);
}

ItemState Widget::GetState() {
  ItemState i = WB_STATE_NORMAL;
  if (disabled_) i = WB_STATE_DISABLED;
  if (MouseOver() && !disabled_) i = WB_STATE_HOVER;

  if (i == WB_STATE_HOVER && GetMouseCaptureItem()) {
    if (GetMouseCaptureItem() != this &&
        !GetMouseCaptureItem()->AllowMouseHighlightWhileCaptureItem()) {
      i = WB_STATE_NORMAL;
    }
  }

  if (InFocus()) i = disabled_ ? WB_STATE_DISABLED_ACTIVE : WB_STATE_ACTIVE;
  return i;
}

void Widget::SetBorderSizes(int32_t Left, int32_t Top, int32_t Right,
                            int32_t Bottom) {
  css_properties_.border_sizes_ = Rect(Left, Top, Right, Bottom);
  CalculateClientPosition();
}

void Widget::SetDisplayProperty(ItemState s, ItemVisualComponent v,
                                int32_t value) {
  GetDisplayDescriptor().SetValue(s, v, value);
}

Font* Widget::GetFont(ItemState State) {
  return css_properties_.GetFont(app_, State);
}

void Widget::ApplyOpacity(DrawAPI* API) {
  if (!API) return;
  Color o = GetDisplayDescriptor().GetColor(GetState(), WB_ITEM_OPACITY);
  const float scaled =
      std::clamp(static_cast<float>(o.A()) * opacity_multiplier_, 0.0f, 255.0f);
  API->SetOpacity(static_cast<uint8_t>(scaled));
}

Size Widget::GetClientWindowSizeDifference() {
  const Rect w = GetWindowRect();
  const Rect c = GetClientRect();

  return Size(w.Width() - c.Width(), w.Height() - c.Height());
}

void Widget::Enable(bool Enabled) { disabled_ = !Enabled; }

bool Widget::IsEnabled() { return !disabled_; }

void Widget::SetChildInFocus(Widget* i) {
  if (!app_) return;
  if (!i) {
    if (GetChildInFocus()) {
      app_->SetFocusedItem(this);
    }
    return;
  }
  if (i->parent_ == this) {
    app_->SetFocusedItem(i);
  }
}

void Widget::SetFont(ItemState State, std::string_view Font) {
  css_properties_.fonts_[State] = Font;
}

void Widget::ContentChanged() {
  if (!GetPositionDescriptor().IsAutoResizer()) return;

  const Size ParentSize = GetWindowRect().Size();
  const Size ClientSize =
      GetPositionDescriptor()
          .GetPadding(GetWindowRect().Size(), GetBorderSizes())
          .Size();

  stored_content_size_ = GetContentSize() + ParentSize - ClientSize;

  if (!app_) return;
  const Rect target_rect =
      parent_
          ? GetPositionDescriptor().GetPosition(
                parent_->GetClientRect().Size(), stored_content_size_,
                GetPosition())
          : Rect(GetPosition().TopLeft(),
                 GetPosition().TopLeft() + stored_content_size_);
  app_->Send(BuildPositionMessage(target_rect));
}

void Widget::ChangeContentOffset(Point ContentOff) {
  if (ContentOff == content_offset_) return;
  content_offset_ = ContentOff;
  MarkLayoutDirty();
  for (uint32_t x = 0; x < NumChildren(); x++) GetChild(x)->UpdateScreenRect();
}

void Widget::ChangeContentOffsetX(int32_t OffsetX) {
  if (!app_) return;
  app_->Send(Message(app_, WBM_CONTENTOFFSETCHANGE, GetGuid(), OffsetX,
                     content_offset_.y));
}

void Widget::ChangeContentOffsetY(int32_t OffsetY) {
  if (!app_) return;
  app_->Send(Message(app_, WBM_CONTENTOFFSETCHANGE, GetGuid(),
                     content_offset_.x, OffsetY));
}

bool Widget::ScrollbarsEnabled() {
  return scroll_state_ && scroll_state_->AnyEnabled();
}

void Widget::SetTreeOpacityMultiplier(float OpacityMul) {
  if (std::isnan(OpacityMul)) {
    OpacityMul = 0.0f;
  } else {
    OpacityMul = std::clamp(OpacityMul, 0.0f, 1.0f);
  }
  opacity_multiplier_ = OpacityMul;
  for (Widget* c : SnapshotChildren(children_)) {
    if (MarkedForDeletion()) break;
    if (c->MarkedForDeletion()) continue;
    c->SetTreeOpacityMultiplier(OpacityMul);
  }
}

float Widget::GetTreeOpacityMultiplier() { return opacity_multiplier_; }

void Widget::ResetStyles() { css_properties_ = CssPropertyBatch(); }

void Widget::ReapplyStyles() {
  if (!app_) return;
  ResetStyles();
  app_->style_manager_.ApplyStyles(this);
  const Rect target_rect =
      parent_ ? GetPositionDescriptor().GetPosition(
                    parent_->GetClientRect().Size(), stored_content_size_,
                    GetPosition())
              : GetPosition();
  Message m = BuildPositionMessage(target_rect, true);
  MessageProc(m);
}

void Widget::SetForcedMouseTransparency(bool transparent) {
  force_mouse_transparent_ = transparent;
}

void Widget::MarkSubtreeForDeletion() {
  marked_for_deletion_.store(true, std::memory_order_release);
  for (auto& child : children_) {
    if (child) {
      child->MarkSubtreeForDeletion();
    }
  }
}

bool Widget::MarkedForDeletion() const {
  return marked_for_deletion_.load(std::memory_order_acquire);
}

const Widget* Widget::GetMouseItem() const {
  return app_ ? app_->GetMouseItem() : nullptr;
}

const Widget* Widget::GetMouseCaptureItem() const {
  return app_ ? app_->GetMouseCaptureItem() : nullptr;
}

const math::Point Widget::GetMousePos() const {
  return app_ ? app_->GetMousePos() : Point(0, 0);
}

void Widget::SelectMouseCursor(renderer::MouseCursor cursor) {
  if (!app_) return;
  app_->SelectMouseCursor(cursor);
}

}  // namespace gui
