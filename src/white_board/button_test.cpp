#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Rect;
using math::Size;

class TestButtonApplication : public Application {
 public:
  void InitHeadlessRoot(const Rect& bounds = Rect(0, 0, 800, 600)) {
    SetRoot(Root::Create(bounds));
  }

  void InitHeadlessAtlas(int32_t width = 64, int32_t height = 64) {
    SetAtlas(std::make_unique<Atlas>(width, height));
  }

  void DispatchPendingMessages() { ProcessPendingMessages(); }
};

class CommandCountingContainer : public Widget {
 public:
  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_COMMAND) {
      ++command_count_;
      return true;
    }
    return Widget::MessageProc(message);
  }

  int command_count() const { return command_count_; }

 private:
  int command_count_ = 0;
};

bool LoadSimpleFont(FontDescription& desc) {
  constexpr int32_t kTexW = 32;
  constexpr int32_t kTexH = 32;
  std::vector<uint8_t> image(static_cast<size_t>(kTexW) * kTexH * 4, 0xFF);
  std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=18 base=14\n"
      "char id=79 x=0 y=0 width=8 height=10 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=75 x=8 y=0 width=8 height=10 xoffset=0 yoffset=0 xadvance=12\n";
  return desc.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt.data()),
                             static_cast<int32_t>(fnt.size()), image.data(),
                             kTexW, kTexH);
}

TEST(ButtonTest, OnlyFiresCommandWhenItOwnedMouseCapture) {
  TestButtonApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto container_owner = std::make_unique<CommandCountingContainer>();
  container_owner->Initialize(app.GetRoot(), Rect(0, 0, 400, 400));
  CommandCountingContainer* container = container_owner.get();
  app.GetRoot()->AddChild(std::move(container_owner));

  Button* btn = Button::Create(container, Rect(50, 50, 150, 90), "Click");

  // 1. Mouse-up over button without prior press on button: no WBM_COMMAND.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 100, 70));
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(container->command_count(), 0);

  // 2. Press on button + release outside button: releases capture, no command.
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 100, 70));
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 300, 300));
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 300, 300));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(container->command_count(), 0);

  // 3. Press on button + release on button: fires WBM_COMMAND once.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 100, 70));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 100, 70));
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(container->command_count(), 1);
  EXPECT_EQ(btn->GetText(), "Click");
}

TEST(ButtonTest, StateReflectsHoverPushCaptureAndDisabled) {
  TestButtonApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Button* btn = Button::Create(app.GetRoot(), Rect(50, 50, 150, 90), "OK");
  EXPECT_EQ(btn->GetState(), WB_STATE_NORMAL);
  EXPECT_FALSE(btn->IsPushed());

  // Pushed toggle state reports WB_STATE_ACTIVE.
  btn->Push(true);
  EXPECT_TRUE(btn->IsPushed());
  EXPECT_EQ(btn->GetState(), WB_STATE_ACTIVE);
  btn->Push(false);
  EXPECT_EQ(btn->GetState(), WB_STATE_NORMAL);

  // Hovering reports WB_STATE_HOVER; pressing reports WB_STATE_ACTIVE.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(btn->GetState(), WB_STATE_HOVER);

  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(btn->GetState(), WB_STATE_ACTIVE);

  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(btn->GetState(), WB_STATE_HOVER);

  // Disabled button reports WB_STATE_DISABLED and ignores clicks.
  btn->Enable(false);
  EXPECT_EQ(btn->GetState(), WB_STATE_DISABLED);
}

TEST(ButtonTest, SetTextAndGetContentSizeUseFontMetrics) {
  TestButtonApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));
  app.InitHeadlessAtlas();

  Button* btn = Button::Create(app.GetRoot(), Rect(0, 0, 100, 30), "OK");
  // Without any font loaded, GetContentSize returns (0, 0).
  EXPECT_EQ(btn->GetContentSize(), Size(0, 0));

  FontDescription desc;
  ASSERT_TRUE(LoadSimpleFont(desc));
  ASSERT_TRUE(app.InitFont("default", &desc));

  btn->SetText("OK");
  EXPECT_EQ(btn->GetText(), "OK");
  const Size content = btn->GetContentSize();
  EXPECT_GT(content.x, 0);
  EXPECT_EQ(content.y, 18);
}

TEST(ButtonTest, RightAndMiddleMouseButtonsDoNotCaptureOrFireCommand) {
  TestButtonApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto container_owner = std::make_unique<CommandCountingContainer>();
  container_owner->Initialize(app.GetRoot(), Rect(0, 0, 400, 400));
  CommandCountingContainer* container = container_owner.get();
  app.GetRoot()->AddChild(std::move(container_owner));

  Button* btn = Button::Create(container, Rect(50, 50, 150, 90), "Click");

  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 100, 70));
  app.DispatchPendingMessages();
  ASSERT_EQ(btn->GetState(), WB_STATE_HOVER);

  // Right-down followed by left-up must not capture, activate, or fire command.
  app.Send(Message(&app, WBM_RIGHTBUTTONDOWN, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(btn->GetState(), WB_STATE_HOVER);
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 100, 70));
  app.Send(Message(&app, WBM_RIGHTBUTTONUP, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(container->command_count(), 0);

  // Middle-down followed by left-up must not capture, activate, or fire.
  app.Send(Message(&app, WBM_MIDDLEBUTTONDOWN, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(btn->GetState(), WB_STATE_HOVER);
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 100, 70));
  app.Send(Message(&app, WBM_MIDDLEBUTTONUP, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(container->command_count(), 0);

  // Releasing right/middle button during a left-button press must not cancel
  // the left-button capture.
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 100, 70));
  app.Send(Message(&app, WBM_RIGHTBUTTONUP, 0, 100, 70));
  app.Send(Message(&app, WBM_MIDDLEBUTTONUP, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), btn);
  EXPECT_EQ(btn->GetState(), WB_STATE_ACTIVE);

  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 100, 70));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(container->command_count(), 1);
}

TEST(ButtonTest, DetachedButtonAndNullParentCreateAreNullSafe) {
  Button detached("Detached");
  EXPECT_EQ(detached.GetState(), WB_STATE_NORMAL);
  detached.Push(true);
  EXPECT_EQ(detached.GetState(), WB_STATE_ACTIVE);
  detached.Enable(false);
  EXPECT_EQ(detached.GetState(), WB_STATE_DISABLED_ACTIVE);

  Message up(nullptr, WBM_LEFTBUTTONUP, detached.GetGuid(), 0, 0);
  EXPECT_TRUE(static_cast<Widget&>(detached).MessageProc(up));

  EXPECT_EQ(Button::Create(nullptr, Rect(0, 0, 10, 10), "x"), nullptr);
  EXPECT_EQ(Label::Create(nullptr, Rect(0, 0, 10, 10), "x"), nullptr);
  EXPECT_EQ(Box::Create(nullptr, Rect(0, 0, 10, 10)), nullptr);
  EXPECT_EQ(Window::Create(nullptr, Rect(0, 0, 10, 10), "x"), nullptr);
  EXPECT_EQ(ContextMenu::Create(nullptr, Rect(0, 0, 10, 10), 0), nullptr);
  EXPECT_EQ(TextBox::Create(nullptr, Rect(0, 0, 10, 10)), nullptr);
}

}  // namespace
}  // namespace gui
