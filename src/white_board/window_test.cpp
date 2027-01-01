#include <gtest/gtest.h>

#include <cstdint>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Point;
using math::Rect;

class TestWindowApplication : public Application {
 public:
  void InitHeadlessRoot(const Rect& bounds = Rect(0, 0, 800, 600)) {
    SetRoot(Root::Create(bounds));
  }

  void DispatchPendingMessages() { ProcessPendingMessages(); }
};

TEST(WindowTest, ClientClickDoesNotCaptureAndTitleBarClickCaptures) {
  TestWindowApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Window* win = Window::Create(app.GetRoot(), Rect(100, 100, 300, 300), "Win",
                               WB_WINDOW_TITLE | WB_WINDOW_MOVEABLE |
                                   WB_WINDOW_RESIZABLE | WB_WINDOW_CLOSEABLE);

  // Click inside client area (center of window): must not capture mouse.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 200, 200));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 200, 200));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseItem(), win);
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(win->GetDragMode(), 0u);

  // Click on title bar (non-client top strip, away from close button/corners):
  // must capture mouse and enter WB_DRAGMODE_MOVE.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 200, 108));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 200, 108));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), win);
  EXPECT_EQ(win->GetDragMode(), WB_DRAGMODE_MOVE);

  // Release left button: must release capture and clear drag mode.
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 200, 108));
  app.DispatchPendingMessages();
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
  EXPECT_EQ(win->GetDragMode(), 0u);
}

TEST(WindowTest, NullTitleCtorAndTitleElementPosPreservedAfterStyle) {
  TestWindowApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  // Passing nullptr for title must not invoke UB.
  Window* win = Window::Create(app.GetRoot(), Rect(50, 50, 350, 250), nullptr);
  EXPECT_EQ(win->GetTitle(), "");

  const Rect expected_title_pos =
      win->GetElementPos(WindowElement::WB_WINELEMENT_TITLE);
  EXPECT_EQ(expected_title_pos.Width(), win->GetWindowRect().Width());
  EXPECT_EQ(expected_title_pos.Height(), 15);

  // Applying a non-pseudo style must not shrink WB_WINELEMENT_TITLE to 10x10.
  EXPECT_TRUE(win->ApplyStyle("border", "2px", {}));
  const Rect after_style_pos =
      win->GetElementPos(WindowElement::WB_WINELEMENT_TITLE);
  EXPECT_EQ(after_style_pos.Width(), win->GetWindowRect().Width());
  EXPECT_EQ(after_style_pos.Height(), 15);
}

TEST(WindowTest, BorderSelectionAreaIdentifiesEdgesCornersAndInterior) {
  TestWindowApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Window* win = Window::Create(app.GetRoot(), Rect(100, 100, 300, 300), "Win");

  // GetBorderSelectionArea requires the window to be the active mouse item and
  // expects screen-space coordinates in [100, 300] x [100, 300].
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 150, 150));
  app.DispatchPendingMessages();
  ASSERT_EQ(app.GetMouseItem(), win);

  EXPECT_EQ(win->GetBorderSelectionArea(Point(101, 101)),
            WB_DRAGMODE_LEFT | WB_DRAGMODE_TOP);
  EXPECT_EQ(win->GetBorderSelectionArea(Point(299, 101)),
            WB_DRAGMODE_RIGHT | WB_DRAGMODE_TOP);
  EXPECT_EQ(win->GetBorderSelectionArea(Point(101, 299)),
            WB_DRAGMODE_LEFT | WB_DRAGMODE_BOTTOM);
  EXPECT_EQ(win->GetBorderSelectionArea(Point(299, 299)),
            WB_DRAGMODE_RIGHT | WB_DRAGMODE_BOTTOM);

  EXPECT_EQ(win->GetBorderSelectionArea(Point(200, 101)), WB_DRAGMODE_TOP);
  EXPECT_EQ(win->GetBorderSelectionArea(Point(200, 299)), WB_DRAGMODE_BOTTOM);
  EXPECT_EQ(win->GetBorderSelectionArea(Point(101, 200)), WB_DRAGMODE_LEFT);
  EXPECT_EQ(win->GetBorderSelectionArea(Point(299, 200)), WB_DRAGMODE_RIGHT);
  EXPECT_EQ(win->GetBorderSelectionArea(Point(200, 200)), 0u);
}

TEST(WindowTest, DragMoveRepositionsWindowAndCloseMarksForDeletion) {
  TestWindowApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Window* win = Window::Create(app.GetRoot(), Rect(100, 100, 300, 300), "Win");

  // Drag title bar by (+40, +25).
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 200, 108));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 200, 108));
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 240, 133));
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 240, 133));
  app.DispatchPendingMessages();

  EXPECT_EQ(win->GetPosition(), Rect(140, 125, 340, 325));
  EXPECT_EQ(win->GetDragMode(), 0u);

  // Sending WBM_CLOSE marks the window for deletion.
  app.Send(Message(&app, WBM_CLOSE, win->GetGuid()));
  app.DispatchPendingMessages();
  EXPECT_TRUE(win->MarkedForDeletion());
}

TEST(WindowTest, ExternalCaptureLossClearsDragMode) {
  TestWindowApplication app;
  app.InitHeadlessRoot(Rect(0, 0, 800, 600));

  Window* win = Window::Create(app.GetRoot(), Rect(100, 100, 300, 300), "Win");
  Widget* other = Label::Create(app.GetRoot(), Rect(400, 100, 500, 150), "Hi");

  // Start dragging the title bar.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 200, 108));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 200, 108));
  app.DispatchPendingMessages();
  ASSERT_EQ(win->GetDragMode(), WB_DRAGMODE_MOVE);
  ASSERT_EQ(app.GetMouseCaptureItem(), win);

  // External capture release clears drag_mode_.
  app.ReleaseCapture();
  EXPECT_EQ(win->GetDragMode(), 0u);

  // Start resizing from left edge, then steal capture via another widget.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 101, 200));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 101, 200));
  app.DispatchPendingMessages();
  ASSERT_EQ(win->GetDragMode(), WB_DRAGMODE_LEFT);

  app.SetCapture(other);
  EXPECT_EQ(win->GetDragMode(), 0u);
  EXPECT_EQ(app.GetMouseCaptureItem(), other);
}

}  // namespace
}  // namespace gui
