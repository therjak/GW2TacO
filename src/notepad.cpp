module taco.notepad;

import file_io;
import math;
import taco.gw2_tactical;
import taco.mumble_link;
import taco.overlay_config;
import whiteboard;
import xml;

using math::Point;
using math::Rect;

bool Notepad::IsMouseTransparent(const Point& client_space_point,
                                 gui::MessageType type) {
  return true;
}

Notepad::Notepad() : GuiType() {}

bool Notepad::Initialize(Widget* parent, const math::Rect& position) {
  Widget::Initialize(parent, position);
  GetApplication()->GenerateGUITemplate(this, "gw2pois", "notepad");

  SetID("notepad");

  auto nptext = base::ReadFileString("notepad.txt");
  if (!nptext) return false;

  auto* tb = dynamic_cast<gui::TextBox*>(FindChildByID("notepad", "textbox"));
  if (!tb) return false;

  tb->SetForcedMouseTransparency(true);
  tb->SetText(*nptext);
  tb->SetCursorPos(0, false);
  return true;
}

Notepad::~Notepad() {
  auto* tb = dynamic_cast<gui::TextBox*>(FindChildByID("notepad", "textbox"));
  if (!tb) return;

  base::WriteFileString("notepad.txt", tb->GetText());
}

gui::Widget* Notepad::Factory(gui::Widget* root, const xml::XMLNode& node,
                              const Rect& pos) {
  return Notepad::Create(root, pos);
}

void Notepad::StartEdit() {
  auto* tb = dynamic_cast<gui::TextBox*>(FindChildByID("notepad", "textbox"));
  if (!tb) return;

  can_set_focus_ = true;
  tb->SetFocus();
  tb->SetCursorPos(tb->GetText().size(), false);
}

void Notepad::OnDraw(gui::DrawAPI* api) {}

bool Notepad::MessageProc(const gui::Message& message) {
  switch (message.Get()) {
    case gui::WBM_FOCUSGAINED: {
      gui::Widget* tb = FindChildByID("notepad", "textbox");
      if (tb->GetGuid() == message.GetTarget()) {
        tb->SetForcedMouseTransparency(false);
      }
    } break;
    case gui::WBM_FOCUSLOST: {
      gui::Widget* tb = FindChildByID("notepad", "textbox");
      if (tb->GetGuid() == message.GetTarget()) {
        tb->SetForcedMouseTransparency(true);
      }
    } break;
  }

  return Widget::MessageProc(message);
}
