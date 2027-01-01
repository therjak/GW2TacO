#include <gtest/gtest.h>
#include <windows.h>

#include <cstdint>
#include <future>
#include <memory>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Point;
using math::Rect;

class TestApplication : public Application {
 public:
  void InitHeadlessRoot(const Rect& bounds = Rect(0, 0, 800, 600)) {
    SetRoot(Root::Create(bounds));
  }

  void DispatchPendingMessages() { ProcessPendingMessages(); }

  void SetMouseCapture(bool capture) override {
    const bool was_captured = os_capture_;
    os_capture_ = capture;
    if (!capture && was_captured) {
      // Simulate Win32 ::ReleaseCapture() synchronously sending
      // WM_CAPTURECHANGED before returning.
      WindowProc(WM_CAPTURECHANGED, 0, 0);
    }
  }
  bool os_capture() const { return os_capture_; }

 private:
  bool os_capture_ = false;
};

class ReentrantSenderWidget : public Widget {
 public:
  explicit ReentrantSenderWidget(int32_t followup_count)
      : followup_count_(followup_count) {}

  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_REPOSITION) {
      const Rect before = message.Rectangle();
      const bool moved_before = message.Moved();
      const bool resized_before = message.Resized();

      // Queue enough follow-up messages to force multiple reallocations of
      // Application::message_buffer_.
      for (int32_t i = 0; i < followup_count_; ++i) {
        GetApplication()->Send(
            Message(GetApplication(), WBM_COMMAND, GetGuid(), i));
      }

      // Verify the dispatched message reference was not invalidated by
      // message_buffer_ reallocation.
      EXPECT_EQ(message.Get(), WBM_REPOSITION);
      EXPECT_EQ(message.GetTarget(), GetGuid());
      EXPECT_EQ(message.Rectangle(), before);
      EXPECT_EQ(message.Moved(), moved_before);
      EXPECT_EQ(message.Resized(), resized_before);
      reposition_handled_ = true;
      return true;
    }

    if (message.Get() == WBM_COMMAND) {
      received_commands_.push_back(message.Data());
      return true;
    }

    return Widget::MessageProc(message);
  }

  bool reposition_handled() const { return reposition_handled_; }
  const std::vector<int32_t>& received_commands() const {
    return received_commands_;
  }

 private:
  int32_t followup_count_;
  bool reposition_handled_ = false;
  std::vector<int32_t> received_commands_;
};

class RootResizeObserverWidget : public Widget {
 public:
  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_ROOTRESIZE) {
      received_sizes_.push_back(message.GetPosition());
      return true;
    }
    return Widget::MessageProc(message);
  }

  const std::vector<Point>& received_sizes() const { return received_sizes_; }

 private:
  std::vector<Point> received_sizes_;
};

TEST(ApplicationMessageTest, SendDuringDispatchSurvivesBufferReallocation) {
  constexpr int32_t kFollowupCount = 128;

  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto widget_owner = std::make_unique<ReentrantSenderWidget>(kFollowupCount);
  widget_owner->Initialize(app.GetRoot(), Rect(10, 20, 300, 400));
  ReentrantSenderWidget* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  // Send a single message so message_buffer_ starts small and reallocates
  // repeatedly while widget->MessageProc() calls app.Send().
  app.Send(Message(&app, WBM_REPOSITION, widget->GetGuid(),
                   Rect(15, 25, 350, 450), true, true));
  app.DispatchPendingMessages();

  EXPECT_TRUE(widget->reposition_handled());
  ASSERT_EQ(widget->received_commands().size(),
            static_cast<size_t>(kFollowupCount));
  for (int32_t i = 0; i < kFollowupCount; ++i) {
    EXPECT_EQ(widget->received_commands()[i], i);
  }
}

TEST(ApplicationMessageTest,
     RootRepositionBroadcastsRootResizeAcrossBufferReallocation) {
  constexpr int32_t kChildCount = 64;
  const Rect kNewBounds(0, 0, 1280, 720);

  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  std::vector<RootResizeObserverWidget*> children;
  children.reserve(kChildCount);
  for (int32_t i = 0; i < kChildCount; ++i) {
    auto child_owner = std::make_unique<RootResizeObserverWidget>();
    child_owner->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
    children.push_back(child_owner.get());
    app.GetRoot()->AddChild(std::move(child_owner));
  }

  // Root::MessageProc loops over all children calling Send(WBM_ROOTRESIZE)
  // while reading message.Rectangle().Width()/Height() on every iteration.
  app.Send(Message(&app, WBM_REPOSITION, app.GetRoot()->GetGuid(), kNewBounds,
                   false, true));
  app.DispatchPendingMessages();

  for (const RootResizeObserverWidget* child : children) {
    ASSERT_EQ(child->received_sizes().size(), 1u);
    EXPECT_EQ(child->received_sizes()[0],
              Point(kNewBounds.Width(), kNewBounds.Height()));
  }
}

class DestroyFlagWidget : public Widget {
 public:
  explicit DestroyFlagWidget(bool* destroyed) : destroyed_(destroyed) {}
  ~DestroyFlagWidget() override { *destroyed_ = true; }

 private:
  bool* destroyed_;
};

TEST(ApplicationMessageTest,
     DisplayWithoutDeviceOrRootCleansTrashWithoutCrashing) {
  TestApplication app;

  // Null root_, null device_, and null API must not crash.
  app.Display(nullptr);
  app.Display();

  app.InitHeadlessRoot(Rect(0, 0, 800, 600));
  bool destroyed = false;
  auto child = std::make_unique<DestroyFlagWidget>(&destroyed);
  child->Initialize(app.GetRoot(), Rect(0, 0, 50, 50));
  Widget* raw = child.get();
  app.GetRoot()->AddChild(std::move(child));
  raw->MarkForDeletion();

  ASSERT_FALSE(destroyed);
  app.Display(nullptr);
  EXPECT_TRUE(destroyed);
}

class DblClickRecorderWidget : public Widget {
 public:
  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_LEFTBUTTONDBLCLK) {
      ++dblclk_count_;
      return true;
    }
    return Widget::MessageProc(message);
  }

  int dblclk_count() const { return dblclk_count_; }

 private:
  int dblclk_count_ = 0;
};

TEST(ApplicationMessageTest, DoubleClickMessagesAreMouseMessagesAndRouteByHit) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  EXPECT_TRUE(Message(&app, WBM_MOUSEMOVE, 0, 0, 0).IsMouseMessage());
  EXPECT_TRUE(Message(&app, WBM_MOUSEWHEEL, 0, 1).IsMouseMessage());
  EXPECT_TRUE(Message(&app, WBM_LEFTBUTTONDBLCLK, 0, 0, 0).IsMouseMessage());
  EXPECT_TRUE(Message(&app, WBM_RIGHTBUTTONDBLCLK, 0, 0, 0).IsMouseMessage());
  EXPECT_TRUE(Message(&app, WBM_MIDDLEBUTTONDBLCLK, 0, 0, 0).IsMouseMessage());
  EXPECT_FALSE(Message(&app, WBM_NONE, 0).IsMouseMessage());
  EXPECT_FALSE(Message(&app, WBM_KEYDOWN, 0, Message::keyboard{'A', 0})
                   .IsMouseMessage());
  EXPECT_FALSE(Message(&app, WBM_COMMAND, 0, 0).IsMouseMessage());

  auto focused_owner = std::make_unique<DblClickRecorderWidget>();
  focused_owner->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  DblClickRecorderWidget* focused = focused_owner.get();
  app.GetRoot()->AddChild(std::move(focused_owner));
  focused->SetFocus();

  auto hovered_owner = std::make_unique<DblClickRecorderWidget>();
  hovered_owner->Initialize(app.GetRoot(), Rect(200, 200, 300, 300));
  DblClickRecorderWidget* hovered = hovered_owner.get();
  app.GetRoot()->AddChild(std::move(hovered_owner));

  // Position mouse over hovered widget while focused widget retains focus.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 250, 250));
  app.Send(Message(&app, WBM_LEFTBUTTONDBLCLK, 0, 250, 250));
  app.DispatchPendingMessages();

  EXPECT_EQ(hovered->dblclk_count(), 1);
  EXPECT_EQ(focused->dblclk_count(), 0);
}

class HoverRecorderWidget : public Widget {
 public:
  void OnMouseEnter() override { ++enter_count_; }
  void OnMouseLeave() override { ++leave_count_; }

  int enter_count() const { return enter_count_; }
  int leave_count() const { return leave_count_; }

 private:
  int enter_count_ = 0;
  int leave_count_ = 0;
};

TEST(ApplicationMessageTest,
     UpdateMouseItemFiresEnterOnFirstHoverAndLeaveWhenLeavingAllWidgets) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto container_owner = std::make_unique<HoverRecorderWidget>();
  container_owner->Initialize(app.GetRoot(), Rect(0, 0, 300, 300));
  HoverRecorderWidget* container = container_owner.get();
  app.GetRoot()->AddChild(std::move(container_owner));

  auto child_a_owner = std::make_unique<HoverRecorderWidget>();
  child_a_owner->Initialize(container, Rect(0, 0, 100, 100));
  HoverRecorderWidget* child_a = child_a_owner.get();
  container->AddChild(std::move(child_a_owner));

  auto child_b_owner = std::make_unique<HoverRecorderWidget>();
  child_b_owner->Initialize(container, Rect(150, 0, 250, 100));
  HoverRecorderWidget* child_b = child_b_owner.get();
  container->AddChild(std::move(child_b_owner));

  // 1. First hover (nullptr -> child_a) must fire OnMouseEnter on child_a and
  // its ancestor container.
  ASSERT_EQ(app.GetMouseItem(), nullptr);
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 50, 50));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseItem(), child_a);
  EXPECT_EQ(child_a->enter_count(), 1);
  EXPECT_EQ(container->enter_count(), 1);
  EXPECT_EQ(child_a->leave_count(), 0);
  EXPECT_EQ(container->leave_count(), 0);

  // 2. Moving to sibling (child_a -> child_b) leaves child_a, enters child_b,
  // and keeps shared ancestor container hovered.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 200, 50));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseItem(), child_b);
  EXPECT_EQ(child_a->leave_count(), 1);
  EXPECT_EQ(child_b->enter_count(), 1);
  EXPECT_EQ(container->enter_count(), 1);
  EXPECT_EQ(container->leave_count(), 0);

  // 3. Moving outside root (child_b -> nullptr) must fire OnMouseLeave on
  // child_b and container.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 900, 900));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseItem(), nullptr);
  EXPECT_EQ(child_b->leave_count(), 1);
  EXPECT_EQ(container->leave_count(), 1);
}

TEST(ApplicationMessageTest,
     MultiButtonCaptureAndCaptureLossMessagesResetStateCleanly) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto widget_owner = std::make_unique<HoverRecorderWidget>();
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  Widget* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  // Releasing one button while another is held must keep OS capture active.
  app.InjectMessage(WM_LBUTTONDOWN, 0, 0);
  app.InjectMessage(WM_RBUTTONDOWN, 0, 0);
  EXPECT_TRUE(app.os_capture());
  EXPECT_TRUE(app.GetLeftButtonState());
  EXPECT_TRUE(app.GetRightButtonState());

  app.InjectMessage(WM_LBUTTONUP, 0, 0);
  EXPECT_FALSE(app.GetLeftButtonState());
  EXPECT_TRUE(app.GetRightButtonState());
  EXPECT_TRUE(app.os_capture());

  app.InjectMessage(WM_RBUTTONUP, 0, 0);
  EXPECT_FALSE(app.GetRightButtonState());
  EXPECT_FALSE(app.os_capture());

  // WM_CAPTURECHANGED clears held button state and widget mouse capture.
  app.InjectMessage(WM_LBUTTONDOWN, 0, 0);
  app.SetCapture(widget);
  ASSERT_EQ(app.GetMouseCaptureItem(), widget);
  app.InjectMessage(WM_CAPTURECHANGED, 0, 0);
  EXPECT_FALSE(app.GetLeftButtonState());
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);

  // WM_CANCELMODE clears button state, widget capture, and OS capture.
  app.InjectMessage(WM_MBUTTONDOWN, 0, 0);
  app.SetCapture(widget);
  app.InjectMessage(WM_CANCELMODE, 0, 0);
  EXPECT_FALSE(app.GetMiddleButtonState());
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_FALSE(app.os_capture());

  // WM_ACTIVATE deactivation (LOWORD(wParam) == 0) clears capture and buttons.
  app.InjectMessage(WM_RBUTTONDOWN, 0, 0);
  app.SetCapture(widget);
  app.InjectMessage(WM_ACTIVATE, 0, 0);
  EXPECT_FALSE(app.GetRightButtonState());
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_FALSE(app.os_capture());
}

TEST(ApplicationMessageTest,
     ButtonUpWithSynchronousCaptureChangedPreservesWidgetCapture) {
  class CaptureReleaseRecorder : public Widget {
   public:
    bool MessageProc(const Message& message) override {
      if (message.Get() == WBM_LEFTBUTTONDOWN ||
          message.Get() == WBM_RIGHTBUTTONDOWN ||
          message.Get() == WBM_MIDDLEBUTTONDOWN) {
        GetApplication()->SetCapture(this);
        return true;
      }
      if (message.Get() == WBM_LEFTBUTTONUP ||
          message.Get() == WBM_RIGHTBUTTONUP ||
          message.Get() == WBM_MIDDLEBUTTONUP) {
        if (GetApplication()->GetMouseCaptureItem() == this) {
          ++captured_up_count_;
          GetApplication()->ReleaseCapture();
        }
        return true;
      }
      return Widget::MessageProc(message);
    }

    int captured_up_count() const { return captured_up_count_; }

   private:
    int captured_up_count_ = 0;
  };

  class CommandRecorder : public Widget {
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

  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  // 1. Clicking a Button must still fire WBM_COMMAND even though releasing OS
  //    capture synchronously triggers WM_CAPTURECHANGED.
  auto container_owner = std::make_unique<CommandRecorder>();
  container_owner->Initialize(app.GetRoot(), Rect(0, 0, 300, 300));
  CommandRecorder* container = container_owner.get();
  app.GetRoot()->AddChild(std::move(container_owner));

  Button* button = Button::Create(container, Rect(10, 10, 110, 50), "Click");
  ASSERT_NE(button, nullptr);

  app.InjectMessage(WM_MOUSEMOVE, 0, MAKELPARAM(50, 30));
  app.InjectMessage(WM_LBUTTONDOWN, 0, MAKELPARAM(50, 30));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), button);
  EXPECT_TRUE(app.os_capture());

  app.InjectMessage(WM_LBUTTONUP, 0, MAKELPARAM(50, 30));
  EXPECT_FALSE(app.os_capture());
  EXPECT_EQ(app.GetMouseCaptureItem(), button);

  app.DispatchPendingMessages();
  EXPECT_EQ(container->command_count(), 1);
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);

  // 2. Releasing L/R/M buttons outside a capturing widget still delivers
  //    WBM_*BUTTONUP to the capturing widget with capture intact.
  auto drag_owner = std::make_unique<CaptureReleaseRecorder>();
  drag_owner->Initialize(app.GetRoot(), Rect(400, 10, 500, 60));
  CaptureReleaseRecorder* drag_widget = drag_owner.get();
  app.GetRoot()->AddChild(std::move(drag_owner));

  for (const auto [down_msg, up_msg] : std::vector<std::pair<UINT, UINT>>{
           {WM_LBUTTONDOWN, WM_LBUTTONUP},
           {WM_RBUTTONDOWN, WM_RBUTTONUP},
           {WM_MBUTTONDOWN, WM_MBUTTONUP}}) {
    app.InjectMessage(WM_MOUSEMOVE, 0, MAKELPARAM(450, 30));
    app.InjectMessage(down_msg, 0, MAKELPARAM(450, 30));
    app.DispatchPendingMessages();
    ASSERT_EQ(app.GetMouseCaptureItem(), drag_widget);

    // Move outside widget before releasing.
    app.InjectMessage(WM_MOUSEMOVE, 0, MAKELPARAM(700, 500));
    app.InjectMessage(up_msg, 0, MAKELPARAM(700, 500));
    EXPECT_FALSE(app.os_capture());
    EXPECT_EQ(app.GetMouseCaptureItem(), drag_widget);

    app.DispatchPendingMessages();
    EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  }
  EXPECT_EQ(drag_widget->captured_up_count(), 3);
}

TEST(ApplicationMessageTest,
     ClickWithoutPrecedingMouseMoveUsesEventPositionAndLParam) {
  class CommandRecorder : public Widget {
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

  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto container_owner = std::make_unique<CommandRecorder>();
  container_owner->Initialize(app.GetRoot(), Rect(0, 0, 400, 400));
  CommandRecorder* container = container_owner.get();
  app.GetRoot()->AddChild(std::move(container_owner));

  Button* button = Button::Create(container, Rect(100, 100, 200, 140), "Click");
  ASSERT_NE(button, nullptr);

  // Inject button down/up via lParam with NO preceding WM_MOUSEMOVE.
  app.InjectMessage(WM_LBUTTONDOWN, 0, MAKELPARAM(150, 120));
  app.InjectMessage(WM_LBUTTONUP, 0, MAKELPARAM(150, 120));
  app.DispatchPendingMessages();

  EXPECT_EQ(container->command_count(), 1);
  EXPECT_EQ(app.GetMouseItem(), button);
}

class DeletingDispatchWidget : public Widget {
 public:
  DeletingDispatchWidget(Widget** target_to_delete, bool* received_flag)
      : target_to_delete_(target_to_delete), received_flag_(received_flag) {}

  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_COMMAND || message.Get() == WBM_KEYDOWN) {
      if (received_flag_) *received_flag_ = true;
      if (target_to_delete_ && *target_to_delete_) {
        (*target_to_delete_)->MarkForDeletion();
      }
      return false;  // Let dispatch continue along the path.
    }
    return Widget::MessageProc(message);
  }

 private:
  Widget** target_to_delete_;
  bool* received_flag_;
};

TEST(ApplicationMessageTest,
     DispatchSkipsWidgetsMarkedForDeletionByEarlierHandler) {
  // 1. Top-down SendMessageToItem: parent marks child for deletion; child must
  //    not receive the message.
  {
    TestApplication app;
    app.InitHeadlessRoot(Rect(0, 0, 800, 600));

    Widget* child_to_delete = nullptr;
    bool parent_received = false;
    bool child_received = false;

    auto parent_owner = std::make_unique<DeletingDispatchWidget>(
        &child_to_delete, &parent_received);
    parent_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
    Widget* parent = parent_owner.get();
    app.GetRoot()->AddChild(std::move(parent_owner));

    auto child_owner =
        std::make_unique<DeletingDispatchWidget>(nullptr, &child_received);
    child_owner->Initialize(parent, Rect(0, 0, 100, 100));
    child_to_delete = child_owner.get();
    parent->AddChild(std::move(child_owner));

    app.Send(Message(&app, WBM_COMMAND, child_to_delete->GetGuid(), 1));
    app.DispatchPendingMessages();

    EXPECT_TRUE(parent_received);
    EXPECT_FALSE(child_received);
  }

  // 2. Bottom-up focus ProcessMessage: focused child marks parent for deletion;
  //    parent must not receive the message.
  {
    TestApplication app;
    app.InitHeadlessRoot(Rect(0, 0, 800, 600));

    Widget* parent_to_delete = nullptr;
    bool parent_received = false;
    bool child_received = false;

    auto parent_owner =
        std::make_unique<DeletingDispatchWidget>(nullptr, &parent_received);
    parent_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 200));
    parent_to_delete = parent_owner.get();
    app.GetRoot()->AddChild(std::move(parent_owner));

    auto child_owner = std::make_unique<DeletingDispatchWidget>(
        &parent_to_delete, &child_received);
    child_owner->Initialize(parent_to_delete, Rect(0, 0, 100, 100));
    Widget* child = child_owner.get();
    parent_to_delete->AddChild(std::move(child_owner));
    child->SetFocus();

    app.Send(Message(&app, WBM_KEYDOWN, 0, Message::keyboard{'A', 0}));
    app.DispatchPendingMessages();

    EXPECT_TRUE(child_received);
    EXPECT_FALSE(parent_received);
  }
}

TEST(ApplicationMessageTest, ParseScreenshotIndexMatchesPrefixAndIgnoresFormatChars) {
  EXPECT_EQ(Application::ParseScreenshotIndex("GW2TacO_0001.png", "GW2TacO"), 1);
  EXPECT_EQ(Application::ParseScreenshotIndex("GW2TacO_0042.png", "GW2TacO"), 42);
  EXPECT_EQ(Application::ParseScreenshotIndex("Other_0005.png", "GW2TacO"), -1);
  EXPECT_EQ(Application::ParseScreenshotIndex("GW2TacO.png", "GW2TacO"), -1);
  EXPECT_EQ(Application::ParseScreenshotIndex("GW2TacO_abc.png", "GW2TacO"), -1);
  EXPECT_EQ(Application::ParseScreenshotIndex("GW2TacO_-5.png", "GW2TacO"), -1);

  // Prefix containing printf format specifiers must be treated literally.
  EXPECT_EQ(Application::ParseScreenshotIndex("shot_%n%s_0007.png", "shot_%n%s"),
            7);
}

TEST(ApplicationMessageTest,
     GenerateGUIFromXMLParsesSignedPosAndSizeAndIgnoresMalformed) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  ASSERT_TRUE(app.LoadXMLLayout(R"(
    <guidescriptor>
      <gui id="test_layout">
        <button id="b1" pos="10,20" size="100,40" />
        <button id="b2" pos="-5,6,55,66" />
        <button id="b3" pos="bad" size="nope" />
      </gui>
    </guidescriptor>
  )"));
  ASSERT_TRUE(app.GenerateGUI(app.GetRoot(), "test_layout"));
  app.DispatchPendingMessages();

  Widget* b1 = app.GetRoot()->FindChildByID("b1");
  ASSERT_NE(b1, nullptr);
  EXPECT_EQ(b1->GetPosition(), Rect(10, 20, 110, 60));

  Widget* b2 = app.GetRoot()->FindChildByID("b2");
  ASSERT_NE(b2, nullptr);
  EXPECT_EQ(b2->GetPosition(), Rect(-5, 6, 55, 66));

  // Malformed pos/size must not clobber the default flowed position with (0,0).
  Widget* b3 = app.GetRoot()->FindChildByID("b3");
  ASSERT_NE(b3, nullptr);
  EXPECT_EQ(b3->GetPosition(), Rect(-5, 68, 15, 88));
}

TEST(ApplicationMessageTest,
     GenerateGUIAndTemplatePreserveSingleCharacterClasses) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  ASSERT_TRUE(app.LoadXMLLayout(R"(
    <guidescriptor>
      <gui id="single_char_gui">
        <button id="b1" class="a  b primary" />
      </gui>
      <guitemplate id="single_char_tpl" class=" x  y ">
        <button id="b2" class="z" />
      </guitemplate>
    </guidescriptor>
  )"));

  ASSERT_TRUE(app.GenerateGUI(app.GetRoot(), "single_char_gui"));
  Widget* b1 = app.GetRoot()->FindChildByID("b1");
  ASSERT_NE(b1, nullptr);
  EXPECT_TRUE(b1->HasClass("a"));
  EXPECT_TRUE(b1->HasClass("b"));
  EXPECT_TRUE(b1->HasClass("primary"));

  ASSERT_TRUE(app.GenerateGUITemplate(app.GetRoot(), "single_char_gui",
                                      "single_char_tpl"));
  EXPECT_TRUE(app.GetRoot()->HasClass("x"));
  EXPECT_TRUE(app.GetRoot()->HasClass("y"));
  Widget* b2 = app.GetRoot()->FindChildByID("b2");
  ASSERT_NE(b2, nullptr);
  EXPECT_TRUE(b2->HasClass("z"));
}

TEST(ApplicationMessageTest,
     RegisterNullUIFactoryCallbackUnregistersAndDoesNotCrash) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  ASSERT_TRUE(app.LoadXMLLayout(R"(
    <guidescriptor>
      <gui id="null_factory_gui">
        <customwidget id="c1" />
      </gui>
    </guidescriptor>
  )"));

  // Registering nullptr for a tag must not crash during GenerateGUI.
  app.RegisterUIFactoryCallback("customwidget", nullptr);
  EXPECT_FALSE(app.GenerateGUI(app.GetRoot(), "null_factory_gui"));
  EXPECT_EQ(app.GetRoot()->FindChildByID("c1"), nullptr);

  // Registering a valid factory works, and re-registering nullptr unregisters
  // it cleanly.
  app.RegisterUIFactoryCallback("customwidget", Button::Factory);
  EXPECT_TRUE(app.GenerateGUI(app.GetRoot(), "null_factory_gui"));
  EXPECT_NE(app.GetRoot()->FindChildByID("c1"), nullptr);

  app.RegisterUIFactoryCallback("customwidget", nullptr);
  EXPECT_FALSE(app.GenerateGUI(app.GetRoot(), "null_factory_gui"));
}

TEST(ApplicationMessageTest, NullSafeApplicationAndRootOperationsDoNotCrash) {
  TestApplication app;

  // Operations before device/atlas/root initialization must be safe no-ops.
  app.TakeScreenshot();
  EXPECT_FALSE(app.LoadSkin("<whiteboardskin></whiteboardskin>"));
  app.ReApplyStyle();
  app.ApplyStyle(nullptr);
  EXPECT_FALSE(app.GenerateGUI(nullptr, "missing"));
  EXPECT_FALSE(app.GenerateGUITemplate(nullptr, "missing", "tmpl"));
  app.RegisterItem(nullptr);
  app.UnRegisterItem(nullptr);

  // Root::MessageProc with null Application* must safely handle WBM_REPOSITION.
  auto detached_root = Root::Create(Rect(0, 0, 100, 100));
  Label::Create(detached_root.get(), Rect(0, 0, 50, 50), "child");

  Message resize(nullptr, WBM_REPOSITION, detached_root->GetGuid(),
                 Rect(0, 0, 200, 200), false, true);
  EXPECT_TRUE(static_cast<Widget*>(detached_root.get())->MessageProc(resize));
}

TEST(ApplicationMessageTest, SnapshotKeyUpDefersTakeScreenshotOutOfWindowProc) {
  class ScreenshotTrackingApplication : public TestApplication {
   public:
    LRESULT CallWindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam) {
      return WindowProc(uMsg, wParam, lParam);
    }

    void TakeScreenshot() override { ++screenshot_calls_; }
    int screenshot_calls() const { return screenshot_calls_; }

   private:
    int screenshot_calls_ = 0;
  };

  ScreenshotTrackingApplication app;
  app.InitHeadlessRoot();

  app.CallWindowProc(WM_KEYUP, VK_SNAPSHOT, 0);
  EXPECT_EQ(app.screenshot_calls(), 0);
}

class ReentrantDispatchWidget : public Widget {
 public:
  explicit ReentrantDispatchWidget(TestApplication* app) : app_(app) {}

  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_COMMAND) {
      received_.push_back(message.Data());
      if (message.Data() == 1 && !reentered_) {
        reentered_ = true;
        app_->Send(Message(app_, WBM_COMMAND, GetGuid(), 3));
        app_->DispatchPendingMessages();
      }
      return true;
    }
    return Widget::MessageProc(message);
  }

  const std::vector<int32_t>& received() const { return received_; }

 private:
  TestApplication* app_;
  bool reentered_ = false;
  std::vector<int32_t> received_;
};

TEST(ApplicationMessageTest,
     ReentrantProcessPendingMessagesDoesNotDoubleDispatch) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto widget_owner = std::make_unique<ReentrantDispatchWidget>(&app);
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  ReentrantDispatchWidget* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  app.Send(Message(&app, WBM_COMMAND, widget->GetGuid(), 0));
  app.Send(Message(&app, WBM_COMMAND, widget->GetGuid(), 1));
  app.Send(Message(&app, WBM_COMMAND, widget->GetGuid(), 2));
  app.DispatchPendingMessages();

  // Message 1 queues message 3 and re-enters ProcessPendingMessages().
  // Earlier messages (0, 1) must not be re-dispatched, and all four messages
  // must be delivered exactly once.
  const std::vector<int32_t> expected = {0, 1, 3, 2};
  EXPECT_EQ(widget->received(), expected);
}

class CrossThreadSendWidget : public Widget {
 public:
  explicit CrossThreadSendWidget(TestApplication* app) : app_(app) {}

  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_COMMAND) {
      received_.push_back(message.Data());
      if (message.Data() == 1) {
        std::promise<void> sent;
        std::future<void> sent_future = sent.get_future();
        std::thread sender([&]() {
          app_->Send(Message(app_, WBM_COMMAND, GetGuid(), 2));
          sent.set_value();
        });
        sent_future.wait();
        sender.join();
      }
      return true;
    }
    return Widget::MessageProc(message);
  }

  const std::vector<int32_t>& received() const { return received_; }

 private:
  TestApplication* app_;
  std::vector<int32_t> received_;
};

TEST(ApplicationMessageTest,
     CrossThreadSendDoesNotBlockDuringProcessPendingMessages) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto widget_owner = std::make_unique<CrossThreadSendWidget>(&app);
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  CrossThreadSendWidget* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  app.Send(Message(&app, WBM_COMMAND, widget->GetGuid(), 1));
  app.DispatchPendingMessages();

  const std::vector<int32_t> expected = {1, 2};
  EXPECT_EQ(widget->received(), expected);
}

class SelfReenqueueWidget : public Widget {
 public:
  explicit SelfReenqueueWidget(TestApplication* app, int max_reenqueues)
      : app_(app), max_reenqueues_(max_reenqueues) {}

  bool MessageProc(const Message& message) override {
    if (message.Get() == WBM_COMMAND) {
      ++handled_count_;
      if (message.Data() < max_reenqueues_) {
        app_->Send(Message(app_, WBM_COMMAND, GetGuid(), message.Data() + 1));
      }
      return true;
    }
    return Widget::MessageProc(message);
  }

  int handled_count() const { return handled_count_; }

 private:
  TestApplication* app_;
  int max_reenqueues_;
  int handled_count_ = 0;
};

TEST(ApplicationMessageTest,
     ProcessPendingMessagesCapsPassesAndDefersRemainingMessages) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  constexpr int kTotalMessages = 20;
  auto widget_owner =
      std::make_unique<SelfReenqueueWidget>(&app, kTotalMessages - 1);
  widget_owner->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  SelfReenqueueWidget* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  app.Send(Message(&app, WBM_COMMAND, widget->GetGuid(), 0));
  app.DispatchPendingMessages();

  // First call must stop at the pass cap rather than looping unboundedly.
  EXPECT_EQ(widget->handled_count(), 16);

  // Deferred messages must still be processed on the next call.
  app.DispatchPendingMessages();
  EXPECT_EQ(widget->handled_count(), kTotalMessages);
}

TEST(ApplicationMessageTest,
     MouseCaptureSkipsWidgetMarkedForDeletion) {
  class RecordingMouseWidget : public Widget {
   public:
    bool MessageProc(const Message& message) override {
      if (message.Get() == WBM_MOUSEMOVE ||
          message.Get() == WBM_LEFTBUTTONUP) {
        ++mouse_messages_;
        return true;
      }
      return Widget::MessageProc(message);
    }

    int mouse_messages() const { return mouse_messages_; }
    void GrabCapture() { SetCapture(); }

   private:
    int mouse_messages_ = 0;
  };

  class DeleteTargetOnLeaveWidget : public Widget {
   public:
    explicit DeleteTargetOnLeaveWidget(Widget* target) : target_(target) {}

    void OnMouseLeave() override {
      if (target_) {
        target_->MarkForDeletion();
      }
    }

   private:
    Widget* target_;
  };

  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  auto capturer_owner = std::make_unique<RecordingMouseWidget>();
  capturer_owner->Initialize(app.GetRoot(), Rect(200, 200, 300, 300));
  RecordingMouseWidget* capturer = capturer_owner.get();
  app.GetRoot()->AddChild(std::move(capturer_owner));

  auto hovered_owner = std::make_unique<DeleteTargetOnLeaveWidget>(capturer);
  hovered_owner->Initialize(app.GetRoot(), Rect(0, 0, 100, 100));
  app.GetRoot()->AddChild(std::move(hovered_owner));

  // Hover the first widget, then give mouse capture to capturer.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 50, 50));
  app.DispatchPendingMessages();
  capturer->GrabCapture();
  ASSERT_EQ(app.GetMouseCaptureItem(), capturer);

  // Moving off hovered triggers OnMouseLeave -> capturer->MarkForDeletion()
  // inside UpdateMouseItem(). Capturer must not receive this mouse message.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 500, 500));
  app.DispatchPendingMessages();

  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(capturer->mouse_messages(), 0);

  // Calling SetCapture() on a widget already marked for deletion must be a
  // no-op and must not route subsequent mouse messages to it.
  capturer->GrabCapture();
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 500, 500));
  app.DispatchPendingMessages();
  EXPECT_EQ(capturer->mouse_messages(), 0);
}

TEST(ApplicationMessageTest,
     DefaultAndPayloadlessMessagesHoldMonostateAndDefaultsAreInitialized) {
  const Message default_msg;
  EXPECT_EQ(default_msg.Get(), WBM_NONE);
  EXPECT_EQ(default_msg.GetTarget(), 0u);
  EXPECT_THROW((void)default_msg.Moved(), std::bad_variant_access);
  EXPECT_THROW((void)default_msg.Resized(), std::bad_variant_access);
  EXPECT_THROW((void)default_msg.Rectangle(), std::bad_variant_access);
  EXPECT_THROW((void)default_msg.Data(), std::bad_variant_access);
  EXPECT_THROW((void)default_msg.GetPosition(), std::bad_variant_access);
  EXPECT_THROW((void)default_msg.Key(), std::bad_variant_access);
  EXPECT_THROW((void)default_msg.MenuContext(), std::bad_variant_access);

  const Message payloadless(nullptr, WBM_CLOSE, 42);
  EXPECT_EQ(payloadless.Get(), WBM_CLOSE);
  EXPECT_EQ(payloadless.GetTarget(), 42u);
  EXPECT_THROW((void)payloadless.Moved(), std::bad_variant_access);
  EXPECT_THROW((void)payloadless.Resized(), std::bad_variant_access);
  EXPECT_THROW((void)payloadless.Rectangle(), std::bad_variant_access);

  const Message::reposition default_reposition{};
  EXPECT_FALSE(default_reposition.moved);
  EXPECT_FALSE(default_reposition.resized);
  const Message::keyboard default_keyboard{};
  EXPECT_EQ(default_keyboard.key, 0);
  EXPECT_EQ(default_keyboard.keyboard_state, 0);
  const Message::menucontext default_menucontext{};
  EXPECT_EQ(default_menucontext.item, 0);
  EXPECT_EQ(default_menucontext.menu, 0u);
}

TEST(ApplicationMessageTest,
     MutationsDuringDispatchCoalesceIntoSingleDeferredHoverUpdate) {
  class HoverCountingApplication : public TestApplication {
   public:
    void ResetHoverCount() { hover_updates_ = 0; }
    int hover_updates() const { return hover_updates_; }

   protected:
    void UpdateMouseItem() override {
      ++hover_updates_;
      TestApplication::UpdateMouseItem();
    }

   private:
    int hover_updates_ = 0;
  };

  HoverCountingApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 400, 400));

  // Position mouse at (50, 50).
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 50, 50));
  app.DispatchPendingMessages();

  class MoverWidget : public Widget {};
  auto mover_owner = std::make_unique<MoverWidget>();
  mover_owner->Initialize(app.GetRoot(), Rect(200, 200, 300, 300));
  Widget* mover = mover_owner.get();
  app.GetRoot()->AddChild(std::move(mover_owner));

  app.ResetHoverCount();

  // Queue three moves crossing (50, 50) in a single dispatch batch.
  app.Send(Message(&app, WBM_REPOSITION, mover->GetGuid(), Rect(0, 0, 100, 100),
                   true, false));
  app.Send(Message(&app, WBM_REPOSITION, mover->GetGuid(),
                   Rect(200, 200, 300, 300), true, false));
  app.Send(Message(&app, WBM_REPOSITION, mover->GetGuid(), Rect(0, 0, 100, 100),
                   true, false));
  app.DispatchPendingMessages();

  // All three mutations during dispatch must coalesce into a single deferred
  // hover update at the end of ProcessPendingMessages().
  EXPECT_EQ(app.hover_updates(), 1);
  EXPECT_EQ(app.GetMouseItem(), mover);
}

TEST(ApplicationMessageTest,
     SameBatchClickAtUnchangedPosFlushesDirtyHoverBeforeDispatch) {
  TestApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 400, 400));

  // Position mouse at (50, 50) over root.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 50, 50));
  app.DispatchPendingMessages();

  class ClickCheckWidget : public Widget {
   public:
    bool saw_self_as_mouse_item = false;

    bool MessageProc(const Message& message) override {
      if (message.Get() == WBM_LEFTBUTTONDOWN) {
        saw_self_as_mouse_item = (GetMouseItem() == this);
        return true;
      }
      return Widget::MessageProc(message);
    }
  };

  auto widget_owner = std::make_unique<ClickCheckWidget>();
  widget_owner->Initialize(app.GetRoot(), Rect(200, 200, 300, 300));
  ClickCheckWidget* widget = widget_owner.get();
  app.GetRoot()->AddChild(std::move(widget_owner));

  // Move widget under (50, 50) and click at the unchanged (50, 50) in one
  // batch.
  app.Send(Message(&app, WBM_REPOSITION, widget->GetGuid(),
                   Rect(0, 0, 100, 100), true, false));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 50, 50));
  app.DispatchPendingMessages();

  EXPECT_TRUE(widget->saw_self_as_mouse_item);
  EXPECT_EQ(app.GetMouseItem(), widget);
}

}  // namespace
}  // namespace gui
