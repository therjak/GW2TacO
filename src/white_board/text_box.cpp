module;
#include <tchar.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <memory>
#include <regex>
#include <string>
#include <utility>
#include <vector>

#include "src/base/color.h"
#include "src/base/logger.h"
#include "src/base/timer.h"
#include "src/core2/window_handler.h"

module whiteboard;

import :application;
import :style_parser;
import :text_box;

using math::Point;
using math::Rect;

namespace gui {

namespace {

bool IsUtf8Continuation(char c) {
  return (static_cast<unsigned char>(c) & 0xC0u) == 0x80u;
}

int32_t Utf8ClampToBoundary(std::string_view text, int32_t pos) {
  const int32_t size = static_cast<int32_t>(text.size());
  pos = std::clamp(pos, 0, size);
  if (pos < size && IsUtf8Continuation(text[pos])) {
    int32_t back = 0;
    while (pos > 0 && back < 3 && IsUtf8Continuation(text[pos])) {
      --pos;
      ++back;
    }
  }
  return pos;
}

uint32_t DecodeUtf8At(std::string_view text, int32_t pos, int32_t* next_pos) {
  const int32_t size = static_cast<int32_t>(text.size());
  if (pos < 0 || pos >= size) {
    if (next_pos) *next_pos = std::clamp(pos, 0, size);
    return 0;
  }

  const unsigned char b0 = static_cast<unsigned char>(text[pos]);
  if (b0 < 0x80u) {
    if (next_pos) *next_pos = pos + 1;
    return b0;
  }

  auto is_cont = [&](int32_t idx) {
    return idx < size && IsUtf8Continuation(text[idx]);
  };

  if ((b0 & 0xE0u) == 0xC0u && is_cont(pos + 1)) {
    const uint32_t cp =
        ((b0 & 0x1Fu) << 6) | (static_cast<unsigned char>(text[pos + 1]) & 0x3Fu);
    if (cp >= 0x80u) {
      if (next_pos) *next_pos = pos + 2;
      return cp;
    }
  } else if ((b0 & 0xF0u) == 0xE0u && is_cont(pos + 1) && is_cont(pos + 2)) {
    const uint32_t cp =
        ((b0 & 0x0Fu) << 12) |
        ((static_cast<unsigned char>(text[pos + 1]) & 0x3Fu) << 6) |
        (static_cast<unsigned char>(text[pos + 2]) & 0x3Fu);
    if (cp >= 0x800u && (cp < 0xD800u || cp > 0xDFFFu)) {
      if (next_pos) *next_pos = pos + 3;
      return cp;
    }
  } else if ((b0 & 0xF8u) == 0xF0u && is_cont(pos + 1) && is_cont(pos + 2) &&
             is_cont(pos + 3)) {
    const uint32_t cp =
        ((b0 & 0x07u) << 18) |
        ((static_cast<unsigned char>(text[pos + 1]) & 0x3Fu) << 12) |
        ((static_cast<unsigned char>(text[pos + 2]) & 0x3Fu) << 6) |
        (static_cast<unsigned char>(text[pos + 3]) & 0x3Fu);
    if (cp >= 0x10000u && cp <= 0x10FFFFu) {
      if (next_pos) *next_pos = pos + 4;
      return cp;
    }
  }

  if (next_pos) *next_pos = pos + 1;
  return 0xFFFDu;
}

int32_t Utf8NextPos(std::string_view text, int32_t pos) {
  int32_t next = pos;
  (void)DecodeUtf8At(text, pos, &next);
  return next;
}

int32_t Utf8PrevPos(std::string_view text, int32_t pos) {
  const int32_t size = static_cast<int32_t>(text.size());
  pos = std::clamp(pos, 0, size);
  if (pos == 0) return 0;
  --pos;
  int32_t back = 0;
  while (pos > 0 && back < 3 && IsUtf8Continuation(text[pos])) {
    --pos;
    ++back;
  }
  return pos;
}

uint16_t ResolveGlyphCodepoint(Font* font, std::string_view text, int32_t pos,
                               int32_t* next_pos, TextTransform transform,
                               bool password, char password_star) {
  const uint32_t cp = DecodeUtf8At(text, pos, next_pos);
  if (password) {
    if (cp == '\n' || cp == '\t') return static_cast<uint16_t>(cp);
    return static_cast<unsigned char>(password_star);
  }
  if (cp <= 0x7Fu) {
    return static_cast<unsigned char>(
        font->ApplyTextTransform(text.data(), text.data() + pos, transform));
  }
  return cp <= 0xFFFFu ? static_cast<uint16_t>(cp) : static_cast<uint16_t>(0xFFFDu);
}

bool IsWordByte(char c) {
  const unsigned char uc = static_cast<unsigned char>(c);
  return uc >= 0x80u || std::isalnum(uc) != 0 || c == '_';
}

}  // namespace

void TextBox::DrawCursor(DrawAPI* API, const Point& p) {
  const ItemState s = GetState();
  Font* font = GetFont(s);
  if (!font) return;
  if (!(((global_timer.GetTime() - cursor_blink_start_time_) / 500) % 2)) {
    API->DrawRect(
        Rect(p + Point(0, 1), p + Point(1, font->GetLineHeight() - 1)),
        Color{0xffffffff});
  }
}

void TextBox::OnDraw(DrawAPI* API) {
  // background
  DrawBackground(API);
  const ItemState i = GetState();
  Font* Font = GetFont(i);
  if (!Font) {
    DrawBorder(API);
    return;
  }
  const auto text_transform = static_cast<TextTransform>(
      GetDisplayDescriptor().GetValue(i, WB_ITEM_TEXTTRANSFORM));
  const int32_t TabWidth = std::max(1, Font->GetWidth(' ') * 4);

  Point Pos = Point(0, 0);
  const Point Offset =
      -Point(GetHScrollbarPos(), GetVScrollbarPos()) + GetTextStartOffset();

  const bool Focus = InFocus() && !GetChildInFocus();  // speedup

  API->IntersectCropRect(ClientToScreen(GetClientRect()));

  Color color = GetDisplayDescriptor().GetColor(i, WB_ITEM_FONTCOLOR);
  Color BackgroundColor(0x00000000);
  Color SelectionColor = Lerp(
      selection_.display_descriptor_.GetColor(WB_STATE_HOVER,
                                              WB_ITEM_BACKGROUNDCOLOR),
      selection_.display_descriptor_.GetColor(WB_STATE_ACTIVE,
                                              WB_ITEM_BACKGROUNDCOLOR),
      std::min(1.0f, (global_timer.GetTime() - higlight_start_time_) / 300.0f));
  if (!InFocus()) {
    SelectionColor = selection_.display_descriptor_.GetColor(
        WB_STATE_NORMAL, WB_ITEM_BACKGROUNDCOLOR);
  }

  for (int32_t x = 0; x < static_cast<int32_t>(text_.size());) {
    if (ColoredText()) {
      // color coding, to be implemented in child classes
      color = GetTextColor(x, color);
    }

    int32_t next_x = x;
    const uint16_t Char = ResolveGlyphCodepoint(
        Font, text_, x, &next_x, text_transform,
        (flags_ & WB_TEXTBOX_PASSWORD) != 0, password_star_);
    int32_t Width = Font->GetWidth(Char);

    if (Char == '\t') {
      Width = (static_cast<int32_t>(Pos.x + TabWidth) / TabWidth) * TabWidth -
              Pos.x;
    }

    // draw selection
    if (!(flags_ & WB_TEXTBOX_NOSELECTION) && x >= selection_start_ &&
        x < selection_end_) {
      const Rect Display =
          Rect(Pos, Point(Pos.x + Width, Pos.y + Font->GetLineHeight())) +
          Offset;
      if (Display.Intersects(GetClientRect())) {
        API->DrawRect(Display, SelectionColor);
      }
    }

    // draw background highlight

    if (GetTextBackground(x, &BackgroundColor)) {
      const Rect Display =
          Rect(Pos, Point(Pos.x + Width, Pos.y + Font->GetLineHeight())) +
          Offset;
      if (Display.Intersects(GetClientRect())) {
        API->DrawRect(Display, BackgroundColor);
      }
    }

    const Point CPos = Pos;

    // special characters
    if (Char == '\n' || Char == '\t') {
      // line feed
      if (Char == '\n' && !(flags_ & WB_TEXTBOX_SINGLELINE)) {
        Pos.x = 0;
        Pos.y += Font->GetLineHeight();
      }
      if (Char == '\t') {
        Pos.x = (static_cast<int32_t>(Pos.x + TabWidth) / TabWidth) * TabWidth;
      }
    } else {
      // draw next character
      const Rect Display =
          Rect(Pos, Point(Pos.x + Width, Pos.y + Font->GetLineHeight())) +
          Offset;
      if (Display.Intersects(GetClientRect())) {
        Font->WriteChar(API, static_cast<int>(Char), Pos + Offset, color);
      }
      Pos.x += Width;
    }

    // draw cursor if needed
    if (Focus && cursor_pos_ == x) DrawCursor(API, CPos + Offset);
    x = next_x;
  }

  // cursor at the end of text
  if (Focus && cursor_pos_ == text_.size()) DrawCursor(API, Pos + Offset);

  DrawBorder(API);

  if (GetMouseCaptureItem() && GetMouseCaptureItem() != this) return;
  if (GetMouseItem() == this &&
      ClientToScreen(GetClientRect()).Contains(GetMousePos())) {
    SelectMouseCursor(renderer::MouseCursor::kText);
  }
}

TextBox::TextBox(int32_t flags)
    : GuiType(),
      cursor_blink_start_time_(global_timer.GetTime()),
      flags_(flags) {}

TextBox::~TextBox() = default;

bool TextBox::Initialize(Widget* Parent, const Rect& Position) {
  selection_.display_descriptor_.SetValue(WB_STATE_NORMAL,
                                          WB_ITEM_BACKGROUNDCOLOR, 0);
  selection_.display_descriptor_.SetValue(WB_STATE_ACTIVE,
                                          WB_ITEM_BACKGROUNDCOLOR, 0xff2b537d);
  selection_.display_descriptor_.SetValue(WB_STATE_HOVER,
                                          WB_ITEM_BACKGROUNDCOLOR, 0xff3399ff);

  SetDisplayProperty(WB_STATE_NORMAL, WB_ITEM_BACKGROUNDCOLOR, 0xff1e1e1e);
  SetDisplayProperty(WB_STATE_ACTIVE, WB_ITEM_BACKGROUNDCOLOR, 0xff1e1e1e);
  SetDisplayProperty(WB_STATE_HOVER, WB_ITEM_BACKGROUNDCOLOR, 0xff1e1e1e);
  SetDisplayProperty(WB_STATE_DISABLED, WB_ITEM_BACKGROUNDCOLOR, 0xff1e1e1e);
  SetDisplayProperty(WB_STATE_DISABLED_ACTIVE, WB_ITEM_BACKGROUNDCOLOR,
                     0xff1e1e1e);

  if (!Widget::Initialize(Parent, Position)) return false;

  EnableHScrollbar(true, true);
  EnableVScrollbar(true, true);

  return true;
}

void TextBox::SetCursorPos(int32_t pos, bool Selecting) {
  pos = Utf8ClampToBoundary(text_, pos);
  cursor_blink_start_time_ = global_timer.GetTime();

  if (flags_ & WB_TEXTBOX_NOSELECTION) {
    Selecting = false;
  }

  if (!Selecting) {
    selection_start_ = selection_end_ = selection_origin_ = cursor_pos_ = pos;
  } else {
    if (selection_start_ == selection_end_)
      selection_origin_ = selection_start_;
    cursor_pos_ = pos;
    selection_start_ = std::min(cursor_pos_, selection_origin_);
    selection_end_ = std::max(cursor_pos_, selection_origin_);
  }

  const ItemState state = GetState();
  Font* Font = GetFont(state);
  if (!Font) {
    OnCursorPosChange(cursor_pos_);
    return;
  }
  const auto text_transform = static_cast<TextTransform>(
      GetDisplayDescriptor().GetValue(state, WB_ITEM_TEXTTRANSFORM));
  const int32_t TabWidth = std::max(1, Font->GetWidth(' ') * 4);

  // adjust scrollbars so cursor is visible

  // determine cursor position in pixels
  Point CPos;
  CPos.y = GetCursorY() * Font->GetLineHeight();
  CPos.x = 0;
  const int32_t Cx = GetCursorX();

  for (int32_t idx = cursor_pos_ - Cx; idx < cursor_pos_;) {
    int32_t next_idx = idx;
    const uint16_t Char = ResolveGlyphCodepoint(
        Font, text_, idx, &next_idx, text_transform,
        (flags_ & WB_TEXTBOX_PASSWORD) != 0, password_star_);
    int32_t Width = Font->GetWidth(Char);

    if (Char == '\t') {
      Width = (static_cast<int32_t>(CPos.x + TabWidth) / TabWidth) * TabWidth -
              CPos.x;
    }

    CPos.x += Width;
    idx = next_idx;
  }

  int32_t CurrCharWidth = Font->GetWidth(' ');
  if (cursor_pos_ < static_cast<int32_t>(text_.size())) {
    int32_t unused_next = cursor_pos_;
    const uint16_t curr_glyph = ResolveGlyphCodepoint(
        Font, text_, cursor_pos_, &unused_next, text_transform,
        (flags_ & WB_TEXTBOX_PASSWORD) != 0, password_star_);
    CurrCharWidth = Font->GetWidth(curr_glyph);
  }

  OnCursorPosChange(cursor_pos_);

  if (flags_ & WB_TEXTBOX_SINGLELINE) return;

  const Rect VisibleRect =
      GetClientRect() + Point(GetHScrollbarPos(), GetVScrollbarPos());
  if (VisibleRect.Contains(CPos) &&
      VisibleRect.Contains(CPos +
                           Point(CurrCharWidth, Font->GetLineHeight()))) {
    return;  // no need to adjust
  }

  if (CPos.x < VisibleRect.x1) {
    SetHScrollbarPos(GetHScrollbarPos() - (VisibleRect.x1 - CPos.x));
  }
  if (CPos.x + CurrCharWidth > VisibleRect.x2) {
    SetHScrollbarPos(GetHScrollbarPos() +
                     (CPos.x + CurrCharWidth - VisibleRect.x2));
  }

  if (CPos.y < VisibleRect.y1) {
    SetVScrollbarPos(GetVScrollbarPos() - (VisibleRect.y1 - CPos.y));
  }
  if (CPos.y + Font->GetLineHeight() > VisibleRect.y2) {
    SetVScrollbarPos(GetVScrollbarPos() +
                     (CPos.y + Font->GetLineHeight() - VisibleRect.y2));
  }
}

void TextBox::SetCursorPosXpxY(int32_t x, int32_t y, bool Selecting) {
  int32_t p = 0;
  const ItemState i = GetState();
  Font* Font = GetFont(i);
  if (!Font) return;
  const auto text_transform = static_cast<TextTransform>(
      GetDisplayDescriptor().GetValue(i, WB_ITEM_TEXTTRANSFORM));
  const int32_t TabWidth = std::max(1, Font->GetWidth(' ') * 4);

  if (!(y < 0 || (y == 0 && x < 0))) {
    int32_t yp = 0;
    while (yp < y) {
      if (p == static_cast<int32_t>(text_.size())) {
        SetCursorPos(p, Selecting);
        return;
      }
      if (text_[p] == '\n') yp++;
      p++;
    }
  }

  int32_t xp = 0;
  while (xp < x) {
    if (p == static_cast<int32_t>(text_.size()) || text_[p] == '\n') {
      // end of line
      SetCursorPos(p, Selecting);
      return;
    }

    int32_t next_p = p;
    const uint16_t Char = ResolveGlyphCodepoint(
        Font, text_, p, &next_p, text_transform,
        (flags_ & WB_TEXTBOX_PASSWORD) != 0, password_star_);
    int32_t Width = Font->GetWidth(Char);

    if (Char == '\t') {
      Width = (static_cast<int32_t>(xp + TabWidth) / TabWidth) * TabWidth - xp;
    }

    xp += Width;
    if (xp > x) break;
    p = next_p;
  }

  SetCursorPos(p, Selecting);
}

void TextBox::RemoveSelectedText() {
  if (selection_start_ != selection_end_) {
    RemoveText(selection_start_, selection_end_ - selection_start_,
               selection_start_);
  }
}

void TextBox::Cut() {
  if (flags_ & WB_TEXTBOX_NOSELECTION) return;
  if (flags_ & (WB_TEXTBOX_DISABLECOPY | WB_TEXTBOX_PASSWORD)) return;
  if (selection_start_ == selection_end_) return;

  Copy();
  RemoveSelectedText();
  desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
  OnTextChange();
}

void TextBox::Copy() {
  if (flags_ & WB_TEXTBOX_NOSELECTION) return;
  if (flags_ & (WB_TEXTBOX_DISABLECOPY | WB_TEXTBOX_PASSWORD)) return;

  const int32_t strt = selection_start_;
  const int32_t end = selection_end_;

  if (selection_start_ == selection_end_) {
    // copy whole line...
  }

  if (strt == end) return;

  Application* app = GetApplication();
  if (!app) return;
  std::string out(text_.substr(strt, end - strt));
  out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
  if (app->SetClipboardText(out)) {
    higlight_start_time_ = global_timer.GetTime();
  } else {
    Log_Warn("[gui] Failed to set clipboard");
  }
}

void TextBox::Paste() {
  Application* app = GetApplication();
  if (!app) return;
  std::string s;
  if (app->GetClipboardText(s)) {
    s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
    if (flags_ & WB_TEXTBOX_SINGLELINE) {
      s.erase(std::remove(s.begin(), s.end(), '\n'), s.end());
    }
    const bool had_selection = (selection_start_ != selection_end_);
    if (!had_selection && s.empty()) {
      return;
    }
    RemoveSelectedText();
    if (!s.empty()) {
      InsertText(cursor_pos_, s, static_cast<int32_t>(s.size()),
                 cursor_pos_ + static_cast<int32_t>(s.size()));
      if (had_selection && !history_.empty()) {
        history_.back().grouped_with_prev_ = true;
      }
    }
    desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
    OnTextChange();
  } else {
    Log_Warn("[gui] Failed to retrieve clipboard data");
  }
}

TextBoxHistoryEntry* TextBox::CreateNewHistoryEntry(bool Remove, int Start,
                                                    int Length) {
  for (; history_.size() > history_position_;) {
    history_.pop_back();
  }

  const int32_t text_len = static_cast<int32_t>(text_.size());
  const int32_t clamped_start = std::clamp<int32_t>(Start, 0, text_len);
  const int32_t clamped_len =
      std::clamp<int32_t>(Length, 0, text_len - clamped_start);

  TextBoxHistoryEntry entry;
  entry.remove_ = Remove;
  entry.start_position_ = clamped_start;
  entry.data_ = text_.substr(static_cast<size_t>(clamped_start),
                             static_cast<size_t>(clamped_len));
  history_.emplace_back(std::move(entry));

  history_position_ = static_cast<uint32_t>(history_.size());

  return &history_.back();
}

void TextBox::Undo() {
  if (history_position_ == 0) {
    return;
  }

  bool continue_group = false;
  do {
    history_position_--;
    const TextBoxHistoryEntry& e = history_[history_position_];
    continue_group = e.grouped_with_prev_ && history_position_ > 0;

    if (e.remove_) {
      InsertText(e.start_position_, e.data_,
                 static_cast<int32_t>(e.data_.size()), e.cursor_pos_before_,
                 false);
    } else {
      RemoveText(e.start_position_, static_cast<int32_t>(e.data_.size()),
                 e.cursor_pos_before_, false);
    }

    if (flags_ & WB_TEXTBOX_NOSELECTION) {
      selection_start_ = selection_end_ = selection_origin_ = cursor_pos_;
    } else {
      selection_start_ = Utf8ClampToBoundary(text_, e.selection_start_before_);
      selection_end_ = Utf8ClampToBoundary(text_, e.selection_end_before_);
      selection_origin_ =
          (cursor_pos_ == selection_start_) ? selection_end_ : selection_start_;
    }
  } while (continue_group);

  desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
  OnTextChange();
}

void TextBox::Redo() {
  if (history_position_ >= history_.size()) {
    return;
  }

  do {
    const TextBoxHistoryEntry& e = history_[history_position_++];

    if (e.remove_) {
      RemoveText(e.start_position_, static_cast<int32_t>(e.data_.size()),
                 e.start_position_, false);
    } else {
      InsertText(e.start_position_, e.data_,
                 static_cast<int32_t>(e.data_.size()),
                 e.start_position_ + static_cast<int32_t>(e.data_.size()),
                 false);
    }
  } while (history_position_ < history_.size() &&
           history_[history_position_].grouped_with_prev_);

  selection_start_ = cursor_pos_;
  selection_end_ = cursor_pos_;
  selection_origin_ = cursor_pos_;
  desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();

  OnTextChange();
}

int32_t TextBox::GetCursorX() {
  int32_t cnt = 0;
  for (int32_t x = cursor_pos_ - 1; x >= 0; x--) {
    if (text_[x] == '\n') return cnt;
    cnt++;
  }
  return cnt;
}

int32_t TextBox::GetCursorY() {
  int32_t cnt = 0;
  for (int32_t x = cursor_pos_ - 1; x >= 0; x--) {
    if (text_[x] == '\n') cnt++;
  }
  return cnt;
}

int32_t TextBox::GetCursorXinPixels() {
  const ItemState i = GetState();
  Font* Font = GetFont(i);
  if (!Font) return 0;
  const auto text_transform = static_cast<TextTransform>(
      GetDisplayDescriptor().GetValue(i, WB_ITEM_TEXTTRANSFORM));
  const int32_t TabWidth = std::max(1, Font->GetWidth(' ') * 4);

  const int32_t c = GetCursorX();
  int32_t Pixels = 0;
  for (int32_t x = cursor_pos_ - c; x < cursor_pos_;) {
    int32_t next_x = x;
    const uint16_t Char = ResolveGlyphCodepoint(
        Font, text_, x, &next_x, text_transform,
        (flags_ & WB_TEXTBOX_PASSWORD) != 0, password_star_);
    int32_t Width = Font->GetWidth(Char);

    if (Char == '\t') {
      Width = (static_cast<int32_t>(Pixels + TabWidth) / TabWidth) * TabWidth -
              Pixels;
    }

    Pixels += Width;
    x = next_x;
  }

  return Pixels;
}

int32_t TextBox::GetLineSize() {
  const int32_t ls = cursor_pos_ - GetCursorX();
  int32_t cnt = 0;
  for (int32_t x = ls; x < static_cast<int32_t>(text_.size()); x++) {
    if (text_[x] == '\n') return cnt;
    cnt++;
  }
  return cnt;
}

int32_t TextBox::GetLineLeadingWhiteSpaceSize() {
  const int32_t ls = cursor_pos_ - GetCursorX();
  int32_t cnt = 0;
  for (int32_t x = ls; x < static_cast<int32_t>(text_.size()); x++) {
    if (text_[x] == '\n' || !std::isspace(static_cast<unsigned char>(text_[x])))
      return cnt;
    cnt++;
  }
  return cnt;
}

Point TextBox::GetTextStartOffset() {
  Point pos(0, 0);
  if (!(flags_ & WB_TEXTBOX_SINGLELINE)) return pos;

  const ItemState i = GetState();
  Font* Font = GetFont(i);
  if (!Font) return pos;
  const auto text_transform = static_cast<TextTransform>(
      GetDisplayDescriptor().GetValue(i, WB_ITEM_TEXTTRANSFORM));
  const Point TextPos = Font->GetTextPosition(
      text_, GetClientRect(), GetCSSProperties().text_align_x_,
      GetCSSProperties().text_align_y_, text_transform);

  if (!IsHScrollbarEnabled()) pos.x = TextPos.x;
  if (!IsVScrollbarEnabled()) pos.y = TextPos.y;

  return pos;
}

int32_t TextBox::GetCursorPosMouse(const Point& screen_pos) {
  const ItemState i = GetState();
  Font* Font = GetFont(i);
  if (!Font) return static_cast<int32_t>(text_.size());
  const auto text_transform = static_cast<TextTransform>(
      GetDisplayDescriptor().GetValue(i, WB_ITEM_TEXTTRANSFORM));
  const int32_t TabWidth = std::max(1, Font->GetWidth(' ') * 4);

  const Point mp = ScreenToClient(screen_pos);
  Point Pos = Point(0, 0);
  const Point Offset =
      -Point(GetHScrollbarPos(), GetVScrollbarPos()) + GetTextStartOffset();
  const Rect cr = GetClientRect();

  if (!(flags_ & WB_TEXTBOX_SINGLELINE) && mp.y < Pos.y + Offset.y) return 0;

  for (int32_t x = 0; x < static_cast<int32_t>(text_.size());) {
    int32_t next_x = x;
    if ((Pos.y + Font->GetLineHeight() + Offset.y >= 0 &&
         Pos.y + Offset.y < cr.Height()) ||
        flags_ & WB_TEXTBOX_SINGLELINE) {
      const uint16_t Char = ResolveGlyphCodepoint(
          Font, text_, x, &next_x, text_transform,
          (flags_ & WB_TEXTBOX_PASSWORD) != 0, password_star_);
      int32_t Width = Font->GetWidth(Char);

      if (Char == '\t') {
        Width = (static_cast<int32_t>(Pos.x + TabWidth) / TabWidth) * TabWidth -
                Pos.x;
      }

      if ((Pos.y + Offset.y <= mp.y &&
           mp.y < Pos.y + Font->GetLineHeight() + Offset.y) ||
          flags_ & WB_TEXTBOX_SINGLELINE) {
        // we're in the correct line
        if (mp.x < Pos.x + Offset.x) return x;  // for line starts
        if (Pos.x + Offset.x <= mp.x && mp.x < Pos.x + Width + Offset.x) {
          // we're in the correct column
          return x;
        }
      }

      Pos.x += Width;
    } else {
      next_x = Utf8NextPos(text_, x);
    }

    if (text_[x] == '\n') {
      if (Pos.y + Offset.y <= mp.y &&
          mp.y < Pos.y + Font->GetLineHeight() + Offset.y) {
        return x;
      }
      Pos.x = 0;
      Pos.y += Font->GetLineHeight();
    }
    x = next_x;
  }
  return text_.size();
}

bool TextBox::MessageProc(const Message& message) {
  switch (message.Get()) {
    default:
      break;
    case WBM_FOCUSGAINED:
      if (message.GetTarget() == GetGuid()) {
        original_text_ = text_;
        pending_high_surrogate_ = 0;
        if (GetChildInFocus()) GetChildInFocus()->ClearFocus();
        return true;
      }
      break;

    case WBM_FOCUSLOST:
      if (message.GetTarget() == GetGuid()) {
        pending_high_surrogate_ = 0;
        if (GetParent() && GetParent()->GetChildInFocus() == this) {
          GetParent()->SetChildInFocus(nullptr);
        }
        return true;
      }
      break;

    case WBM_REPOSITION: {
      const bool b = Widget::MessageProc(message);
      int32_t mi = 0, ma = 0, vi = 0;
      GetHScrollbarParameters(&mi, &ma, &vi);
      SetHScrollbarParameters(mi, ma, GetClientRect().Width());
      GetVScrollbarParameters(&mi, &ma, &vi);
      SetVScrollbarParameters(mi, ma, GetClientRect().Height());
      const int32_t saved_start = selection_start_;
      const int32_t saved_end = selection_end_;
      const int32_t saved_origin = selection_origin_;
      SetCursorPos(cursor_pos_, false);
      if (!(flags_ & WB_TEXTBOX_NOSELECTION)) {
        selection_start_ = saved_start;
        selection_end_ = saved_end;
        selection_origin_ = saved_origin;
      }
      return b;
    } break;

    case WBM_LEFTBUTTONDOWN:
      if (GetMouseItem() != this) break;
      if (Widget::MessageProc(message)) return true;
      SetCapture();
      SetCursorPos(GetCursorPosMouse(message.GetPosition()),
                   GetApplication() && GetApplication()->GetShiftState());
      desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
      return true;

    case WBM_LEFTBUTTONDBLCLK:
      if (GetMouseItem() != this) break;
      if (Widget::MessageProc(message)) return true;
      if (GetApplication() && GetApplication()->GetShiftState()) return true;
      SelectWord(GetCursorPosMouse(message.GetPosition()));
      return true;

    case WBM_MOUSEMOVE:
      if (Widget::MessageProc(message)) return true;
      if (GetMouseCaptureItem() == this) {
        SetCursorPos(GetCursorPosMouse(message.GetPosition()), true);
        desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
      }
      return true;

    case WBM_MOUSEWHEEL: {
      Font* Font = GetFont(GetState());
      if (Font) {
        SetVScrollbarPos(
            GetVScrollbarPos() - message.Data() * 3 * Font->GetLineHeight(),
            true);
      }
    }
      return true;

    case WBM_LEFTBUTTONUP:
      if (Widget::MessageProc(message)) return true;
      if (GetMouseCaptureItem() == this) {
        (void)ReleaseCapture();
      }
      return true;

    case WBM_KEYDOWN: {
      if (!InFocus() || GetChildInFocus()) break;
      if (message.KeyboardState() & WB_KBSTATE_ALT &&
          message.KeyboardState() & WB_KBSTATE_CTRL) {
        break;  // altgr
      }

      Font* Font = GetFont(GetState());

      // handle cursor movement keys
      switch (message.Key()) {
        case VK_LEFT:
          SetCursorPos(Utf8PrevPos(text_, cursor_pos_),
                       message.KeyboardState() & WB_KBSTATE_SHIFT);
          desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
          return true;

        case VK_RIGHT:
          SetCursorPos(Utf8NextPos(text_, cursor_pos_),
                       message.KeyboardState() & WB_KBSTATE_SHIFT);
          desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
          return true;

        case VK_UP:
          SetCursorPosXpxY(desired_cursor_pos_x_in_pixels_, GetCursorY() - 1,
                           message.KeyboardState() & WB_KBSTATE_SHIFT);
          return true;

        case VK_DOWN:
          SetCursorPosXpxY(desired_cursor_pos_x_in_pixels_, GetCursorY() + 1,
                           message.KeyboardState() & WB_KBSTATE_SHIFT);
          return true;

        case VK_PRIOR: {  // page up
          const int32_t line_height = Font ? Font->GetLineHeight() : 0;
          if (line_height > 0) {
            const int32_t page_lines = GetClientRect().Height() / line_height;
            SetVScrollbarPos(GetVScrollbarPos() - page_lines * line_height,
                             true);
            SetCursorPosXpxY(
                desired_cursor_pos_x_in_pixels_,
                GetVScrollbarPos() ? GetCursorY() - page_lines : 0,
                message.KeyboardState() & WB_KBSTATE_SHIFT);
          }
          return true;
        }

        case VK_NEXT: {  // page down
          const int32_t line_height = Font ? Font->GetLineHeight() : 0;
          if (line_height > 0) {
            const int32_t page_lines = GetClientRect().Height() / line_height;
            SetVScrollbarPos(GetVScrollbarPos() + page_lines * line_height,
                             true);
            SetCursorPosXpxY(desired_cursor_pos_x_in_pixels_,
                             GetCursorY() + page_lines,
                             message.KeyboardState() & WB_KBSTATE_SHIFT);
          }
          return true;
        }

        case VK_HOME:
          SetHScrollbarPos(0);
          if (message.KeyboardState() & WB_KBSTATE_CTRL) {
            SetCursorPos(0, message.KeyboardState() & WB_KBSTATE_SHIFT);
            desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
            return true;
          }

          // skip to the start of the line
          if (GetCursorX() == GetLineLeadingWhiteSpaceSize()) {
            SetCursorPos(cursor_pos_ - GetCursorX(),
                         message.KeyboardState() & WB_KBSTATE_SHIFT);
          } else {
            SetCursorPos(
                cursor_pos_ - GetCursorX() + GetLineLeadingWhiteSpaceSize(),
                message.KeyboardState() & WB_KBSTATE_SHIFT);
          }
          desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
          return true;

        case VK_END: {
          const bool selecting =
              (message.KeyboardState() & WB_KBSTATE_SHIFT) != 0;
          if (message.KeyboardState() & WB_KBSTATE_CTRL) {
            SetCursorPos(static_cast<int32_t>(text_.size()), selecting);
            desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
            return true;
          }

          int32_t pos = cursor_pos_;
          while (pos < static_cast<int32_t>(text_.size()) &&
                 text_[pos] != '\n') {
            ++pos;
          }
          SetCursorPos(pos, selecting);
          desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
          return true;
        }

        case VK_RETURN:
          if (flags_ & WB_TEXTBOX_SINGLELINE) {
            if (Application* app = GetApplication()) {
              app->Send(Message(app, WBM_COMMAND, GetGuid()));
            }
            ClearFocus();
            return true;
          }
          break;

        case VK_DELETE:
          if (message.KeyboardState() & WB_KBSTATE_SHIFT) {
            Cut();
          } else {
            if (cursor_pos_ < 0 ||
                cursor_pos_ >= static_cast<int32_t>(text_.size())) {
              RemoveSelectedText();
              OnTextChange();
              return true;
            }

            if (selection_start_ == selection_end_) {
              const int32_t next = Utf8NextPos(text_, cursor_pos_);
              RemoveText(cursor_pos_, next - cursor_pos_, cursor_pos_);
            } else {
              RemoveSelectedText();
            }
            desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
            OnTextChange();
          }
          return true;

        case VK_ESCAPE:
          if ((flags_ & WB_TEXTBOX_SINGLELINE)) {
            SetTextInternal(original_text_, false, false);
            if (Application* app = GetApplication()) {
              app->Send(Message(app, WBM_COMMAND, GetGuid()));
            }
            ClearFocus();
            return true;
          }

          return true;

        case VK_INSERT:
          if (message.KeyboardState() & WB_KBSTATE_CTRL) {
            Copy();
          } else if (message.KeyboardState() & WB_KBSTATE_SHIFT) {
            Paste();
          }
          return true;

        case 'X':
          if (message.KeyboardState() & WB_KBSTATE_CTRL) Cut();
          return true;

        case 'C':
          if (message.KeyboardState() & WB_KBSTATE_CTRL) Copy();
          return true;

        case 'V':
          if (message.KeyboardState() & WB_KBSTATE_CTRL) Paste();
          return true;

        case 'A':  // select all
          if ((message.KeyboardState() & WB_KBSTATE_CTRL) &&
              !(flags_ & WB_TEXTBOX_NOSELECTION)) {
            SetCursorPos(0, false);
            SetCursorPos(static_cast<int32_t>(text_.size()), true);
          }
          return true;

        case 'Z':
          if (message.KeyboardState() & WB_KBSTATE_CTRL) Undo();
          return true;

        case 'Y':
          if (message.KeyboardState() & WB_KBSTATE_CTRL) Redo();
          return true;
      }

      return false;
    }
    case WBM_CHAR:
      if (!InFocus() || GetChildInFocus()) break;
      if (!(message.KeyboardState() & WB_KBSTATE_CTRL &&
            message.KeyboardState() & WB_KBSTATE_ALT)) {  // altgr
        if (message.KeyboardState() & (WB_KBSTATE_ALT | WB_KBSTATE_CTRL)) {
          return true;  // these should be handled by the keydown messages
        }
      }

      if (message.Key() == VK_BACK) {
        pending_high_surrogate_ = 0;
        if (selection_start_ == selection_end_) {
          if (!cursor_pos_) return true;
          const int32_t prev = Utf8PrevPos(text_, cursor_pos_);
          RemoveText(prev, cursor_pos_ - prev, prev);
        } else {
          RemoveSelectedText();
        }
        OnTextChange();

        return true;
      }

      if (message.Key() == VK_ESCAPE) {
        pending_high_surrogate_ = 0;
        selection_start_ = selection_end_ = selection_origin_ = cursor_pos_;
        return true;  // shouldn't produce text
      }

      if ((flags_ & WB_TEXTBOX_SINGLELINE) && message.Key() == VK_RETURN) {
        pending_high_surrogate_ = 0;
        return true;  // already handled in the keydown message
      }

      // translate VK_RETURN to '\n':

      int32_t Key = message.Key();

      if (message.Key() == VK_RETURN) Key = '\n';

      // Combine UTF-16 surrogate pairs delivered across two WM_CHAR messages.
      if (Key >= 0xD800 && Key <= 0xDBFF) {
        pending_high_surrogate_ = static_cast<uint16_t>(Key);
        return true;
      }
      if (Key >= 0xDC00 && Key <= 0xDFFF) {
        if (pending_high_surrogate_ == 0) {
          return true;
        }
        const uint32_t hi = pending_high_surrogate_;
        const uint32_t lo = static_cast<uint32_t>(Key);
        pending_high_surrogate_ = 0;
        Key = static_cast<int32_t>(0x10000u + ((hi - 0xD800u) << 10) +
                                   (lo - 0xDC00u));
      } else {
        pending_high_surrogate_ = 0;
      }

      // Encode Unicode codepoint as UTF-8 into an explicit-length buffer.
      if (Key <= 0 || Key > 0x10FFFF) {
        return true;
      }
      const uint32_t cp = static_cast<uint32_t>(Key);
      char utf8[4];
      int32_t utf8_len = 0;
      if (cp <= 0x7Fu) {
        utf8[0] = static_cast<char>(cp);
        utf8_len = 1;
      } else if (cp <= 0x7FFu) {
        utf8[0] = static_cast<char>(0xC0u | (cp >> 6));
        utf8[1] = static_cast<char>(0x80u | (cp & 0x3Fu));
        utf8_len = 2;
      } else if (cp <= 0xFFFFu) {
        utf8[0] = static_cast<char>(0xE0u | (cp >> 12));
        utf8[1] = static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
        utf8[2] = static_cast<char>(0x80u | (cp & 0x3Fu));
        utf8_len = 3;
      } else {
        utf8[0] = static_cast<char>(0xF0u | (cp >> 18));
        utf8[1] = static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu));
        utf8[2] = static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
        utf8[3] = static_cast<char>(0x80u | (cp & 0x3Fu));
        utf8_len = 4;
      }

      // insert character
      const bool had_selection = (selection_start_ != selection_end_);
      RemoveSelectedText();
      InsertText(cursor_pos_, std::string_view(utf8, utf8_len), utf8_len,
                 cursor_pos_ + utf8_len);
      if (had_selection && !history_.empty()) {
        history_.back().grouped_with_prev_ = true;
      }

      PostCharInsertion(cursor_pos_, Key);

      desired_cursor_pos_x_in_pixels_ = GetCursorXinPixels();
      OnTextChange();

      return true;  // this captures all character inputs which should be fine
  }

  return Widget::MessageProc(message);
}

void TextBox::SetText(std::string_view val, bool EnableUndo) {
  SetTextInternal(val, EnableUndo, true);
}

void TextBox::SetTextInternal(std::string_view val, bool EnableUndo,
                              bool nonHumanInteraction) {
  std::string sanitized(val);
  sanitized.erase(std::remove(sanitized.begin(), sanitized.end(), '\r'),
                  sanitized.end());
  if (flags_ & WB_TEXTBOX_SINGLELINE) {
    sanitized.erase(std::remove(sanitized.begin(), sanitized.end(), '\n'),
                    sanitized.end());
  }

  if (!EnableUndo) {
    original_text_ = text_ = std::move(sanitized);
    history_.clear();
    history_position_ = 0;
  } else {
    const bool had_text = !text_.empty();
    if (had_text) {
      RemoveText(0, static_cast<int32_t>(text_.size()), 0);
    }
    if (!sanitized.empty()) {
      InsertText(0, sanitized, static_cast<int32_t>(sanitized.size()),
                 static_cast<int32_t>(sanitized.size()));
      if (had_text && !history_.empty()) {
        history_.back().grouped_with_prev_ = true;
      }
    }
  }

  SetCursorPos(static_cast<int32_t>(text_.size()), false);
  OnTextChange(nonHumanInteraction != 0);
}

void TextBox::OnTextChange(bool nonHumanInteraction /* = false*/) {
  if (GetApplication()) {
    GetApplication()->Send(
        Message(GetApplication(), WBM_TEXTCHANGED, GetGuid(),
                GetFocusItem() == this && !nonHumanInteraction));
  }

  // calculate new scrollbar data
  const ItemState i = GetState();
  Font* Font = GetFont(i);
  if (!Font) return;

  const auto text_transform = static_cast<TextTransform>(
      GetDisplayDescriptor().GetValue(i, WB_ITEM_TEXTTRANSFORM));
  const int32_t TabWidth = std::max(1, Font->GetWidth(' ') * 4);

  Point Size = Point(0, Font->GetLineHeight());
  int32_t XSize = 0;

  for (int32_t x = 0; x < static_cast<int32_t>(text_.size());) {
    int32_t next_x = x;
    const uint16_t Char = ResolveGlyphCodepoint(
        Font, text_, x, &next_x, text_transform,
        (flags_ & WB_TEXTBOX_PASSWORD) != 0, password_star_);
    int32_t Width = Font->GetWidth(Char);

    if (Char == '\t') {
      Width = (static_cast<int32_t>(XSize + TabWidth) / TabWidth) * TabWidth -
              XSize;
    }

    XSize += Width;

    if (text_[x] == '\n') {
      Size.x = std::max(Size.x, XSize);
      Size.y += Font->GetLineHeight();
      XSize = 0;
    }
    x = next_x;
  }

  SetHScrollbarParameters(0, std::max(XSize, Size.x), GetClientRect().Width());
  SetVScrollbarParameters(0, Size.y, GetClientRect().Height());

  if (GetClientRect().Width() >= std::max(XSize, Size.x)) {
    SetHScrollbarPos(0, true);
  }
  if (GetClientRect().Height() >= Size.y) SetVScrollbarPos(0, true);

  DoSyntaxHighlight();
}

void TextBox::InsertText(int32_t Position, std::string_view txt, int32_t Length,
                         int32_t CursorPosAfter, bool ChangeHistory) {
  const int32_t pos = Utf8ClampToBoundary(text_, Position);
  const size_t insert_len =
      Length > 0 ? std::min<size_t>(static_cast<size_t>(Length), txt.size())
                 : 0;
  if (insert_len == 0) {
    SetCursorPos(CursorPosAfter, false);
    return;
  }

  const std::string_view slice = txt.substr(0, insert_len);

  if (ChangeHistory) {
    TextBoxHistoryEntry* e =
        CreateNewHistoryEntry(false, pos, static_cast<int32_t>(insert_len));
    e->cursor_pos_before_ = cursor_pos_;
    e->selection_start_before_ = selection_start_;
    e->selection_end_before_ = selection_end_;
    e->data_ = std::string(slice);
  }

  text_.insert(static_cast<size_t>(pos), slice);

  SetCursorPos(CursorPosAfter, false);
}

void TextBox::RemoveText(int32_t Position, int32_t Length,
                         int32_t CursorPosAfter, bool ChangeHistory) {
  const int32_t text_len = static_cast<int32_t>(text_.size());
  const int32_t pos = std::clamp<int32_t>(Position, 0, text_len);
  const int32_t len = std::clamp<int32_t>(Length, 0, text_len - pos);

  if (len == 0) {
    SetCursorPos(CursorPosAfter, false);
    return;
  }

  if (ChangeHistory) {
    TextBoxHistoryEntry* e = CreateNewHistoryEntry(true, pos, len);
    e->cursor_pos_before_ = cursor_pos_;
    e->selection_start_before_ = selection_start_;
    e->selection_end_before_ = selection_end_;
  }

  text_.erase(static_cast<size_t>(pos), static_cast<size_t>(len));

  SetCursorPos(CursorPosAfter, false);
}

void TextBox::SetSelection(int32_t start, int32_t end) {
  if (flags_ & WB_TEXTBOX_NOSELECTION) {
    selection_start_ = selection_end_ = selection_origin_ = cursor_pos_;
    return;
  }
  const int32_t clamped_start = Utf8ClampToBoundary(text_, start);
  const int32_t clamped_end = Utf8ClampToBoundary(text_, end);
  selection_start_ = std::min(clamped_start, clamped_end);
  selection_end_ = std::max(clamped_start, clamped_end);
  selection_origin_ = selection_start_;
}

Color TextBox::GetTextColor(int32_t Index, const Color& DefaultColor) {
  return DefaultColor;
}

bool TextBox::ApplyParsedStyle(const ParsedDeclaration& decl,
                               const std::vector<std::string>& pseudo) {
  bool element_target = false;
  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "selection") {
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
    if (pseudo[x] == "selection") {
      handled |= ApplyParsedDeclaration(selection_, skin, decl, pseudo);
    }
  }
  return handled;
}

bool TextBox::ApplyStyle(std::string_view prop, std::string_view value,
                         const std::vector<std::string>& pseudo) {
  bool ElementTarget = false;

  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "selection") {
      ElementTarget = true;
      break;
    }
  }

  if (!ElementTarget) return Widget::ApplyStyle(prop, value, pseudo);

  bool Handled = false;

  for (size_t x = 1; x < pseudo.size(); x++) {
    if (pseudo[x] == "selection") {
      Handled |= selection_.ApplyStyle(this, prop, value, pseudo);
      continue;
    }
  }

  return Handled;
}

Widget* TextBox::Factory(Widget* Root, const xml::XMLNode& node, const Rect& Pos) {
  int32_t Flags = 0;
  if (node.HasAttribute("singleline")) {
    int32_t b = 0;
    node.GetAttributeAsInteger("singleline", &b);
    if (b != 0) Flags |= WB_TEXTBOX_SINGLELINE;
  }

  if (node.HasAttribute("password")) {
    int32_t b = 0;
    node.GetAttributeAsInteger("password", &b);
    if (b != 0) Flags |= WB_TEXTBOX_PASSWORD | WB_TEXTBOX_DISABLECOPY;
  }

  if (node.HasAttribute("linenumbers")) {
    int32_t b = 0;
    node.GetAttributeAsInteger("linenumbers", &b);
    if (b != 0) Flags |= WB_TEXTBOX_LINENUMS;
  }

  if (node.HasAttribute("selection")) {
    int32_t b = 0;
    node.GetAttributeAsInteger("selection", &b);
    if (b == 0) Flags |= WB_TEXTBOX_NOSELECTION;
  }

  auto textbox = TextBox::Create(Root, Pos, Flags);
  if (!textbox) return nullptr;
  if (node.HasAttribute("text")) {
    textbox->SetTextInternal(node.GetAttribute("text"), false, true);
  }

  if (Flags & WB_TEXTBOX_SINGLELINE) {
    textbox->EnableHScrollbar(false, false);
    textbox->EnableVScrollbar(false, false);
  }

  return textbox;
}

void TextBox::SelectWord(int32_t CharacterInWord) {
  if (flags_ & WB_TEXTBOX_NOSELECTION) return;
  if (CharacterInWord < 0 ||
      CharacterInWord >= static_cast<int32_t>(text_.size())) {
    return;
  }
  CharacterInWord = Utf8ClampToBoundary(text_, CharacterInWord);

  const bool IsWhiteSpace =
      std::isspace(static_cast<unsigned char>(text_[CharacterInWord])) != 0;
  const bool IsWordChar = IsWordByte(text_[CharacterInWord]);
  if (!IsWhiteSpace && !IsWordChar) {
    SetCursorPos(CharacterInWord, false);
    SetCursorPos(Utf8NextPos(text_, CharacterInWord), true);
    return;
  }

  int32_t Start = CharacterInWord;
  int32_t End = CharacterInWord;

  if (IsWhiteSpace) {
    while (Start >= 0 &&
           std::isspace(static_cast<unsigned char>(text_[Start])) &&
           text_[Start] != '\n' && text_[Start] != '\r') {
      Start--;
    }
    while (End < static_cast<int32_t>(text_.size()) &&
           std::isspace(static_cast<unsigned char>(text_[End])) &&
           text_[End] != '\n' && text_[End] != '\r') {
      End++;
    }
  } else {
    while (Start >= 0 && IsWordByte(text_[Start])) {
      Start--;
    }
    while (End < static_cast<int32_t>(text_.size()) && IsWordByte(text_[End])) {
      End++;
    }
  }

  Start++;
  SetCursorPos(Start, false);
  SetCursorPos(End, true);
}

}  // namespace gui
