#include <gtest/gtest.h>
#include <windows.h>

#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>

import math;
import whiteboard;

namespace gui {
namespace {

using math::Rect;

class TestTextBoxApplication : public Application {
 public:
  void InitHeadlessRoot(const Rect& bounds = Rect(0, 0, 800, 600)) {
    SetRoot(Root::Create(bounds));
  }
};

class TestTextBox : public TextBox {
 public:
  explicit TestTextBox(int32_t flags = WB_TEXTBOX_SINGLELINE)
      : TextBox(flags) {}

  static TestTextBox* CreateForTest(Widget* parent, std::string_view text,
                                    int32_t flags = WB_TEXTBOX_SINGLELINE) {
    auto box = std::make_unique<TestTextBox>(flags);
    box->Initialize(parent, Rect(0, 0, 200, 30));
    box->SetText(text);
    TestTextBox* raw = box.get();
    parent->AddChild(std::move(box));
    return raw;
  }

  void CallSelectWord(int32_t index) { SelectWord(index); }
  bool DispatchMessage(const Message& message) { return MessageProc(message); }
  void CallInsertText(int32_t pos, std::string_view text, int32_t length,
                      int32_t cursor_after) {
    InsertText(pos, text, length, cursor_after);
  }
};

TEST(TextBoxTest, SelectWordAtStartAndEndOfStringSelectsFullWordWithoutOOB) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  // Single word spanning the entire string: exercises Start reaching -1 and
  // End reaching text_.size() without truncating the last character.
  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "hello_world");

  box->CallSelectWord(0);
  EXPECT_EQ(box->GetSelectionStart(), 0);
  EXPECT_EQ(box->GetSelectionEnd(), 11);
  EXPECT_EQ(box->GetSelectedText(), "hello_world");

  // Clicking directly on '_' should select the entire identifier as well.
  box->CallSelectWord(5);
  EXPECT_EQ(box->GetSelectionStart(), 0);
  EXPECT_EQ(box->GetSelectionEnd(), 11);
  EXPECT_EQ(box->GetSelectedText(), "hello_world");

  // Clicking on the last character should include the final character.
  box->CallSelectWord(10);
  EXPECT_EQ(box->GetSelectionStart(), 0);
  EXPECT_EQ(box->GetSelectionEnd(), 11);
  EXPECT_EQ(box->GetSelectedText(), "hello_world");
}

TEST(TextBoxTest, SelectWordHandlesMultipleWordsPunctuationAndTrailingSpaces) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "foo.bar   ");

  box->CallSelectWord(1);
  EXPECT_EQ(box->GetSelectedText(), "foo");

  box->CallSelectWord(3);
  EXPECT_EQ(box->GetSelectedText(), ".");

  box->CallSelectWord(5);
  EXPECT_EQ(box->GetSelectedText(), "bar");

  // Trailing whitespace at end-of-string should not truncate the last space.
  box->CallSelectWord(8);
  EXPECT_EQ(box->GetSelectedText(), "   ");
}

TEST(TextBoxTest, CharMessageInsertsAsciiNewlineAndMultiByteUtf8Safely) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "", 0);
  box->SetFocus();

  const int32_t codepoints[] = {'a', VK_RETURN, 0x00E9, 0x2605, 0x1F600};
  for (int32_t cp : codepoints) {
    EXPECT_TRUE(box->DispatchMessage(
        Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{cp, 0})));
  }

  EXPECT_EQ(box->GetText(), "a\n\xC3\xA9\xE2\x98\x85\xF0\x9F\x98\x80");

  // Undo should cleanly remove the last 4-byte UTF-8 character.
  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(), Message::keyboard{'Z', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetText(), "a\n\xC3\xA9\xE2\x98\x85");
}

TEST(TextBoxTest, InsertTextRespectsExplicitLengthAndMatchesUndoHistory) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "");
  box->SetFocus();

  box->CallInsertText(0, "abcdef", 3, 3);
  EXPECT_EQ(box->GetText(), "abc");

  // Undo must remove the exact 3 inserted characters, leaving the box empty.
  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(), Message::keyboard{'Z', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetText(), "");
}

}  // namespace
}  // namespace gui
