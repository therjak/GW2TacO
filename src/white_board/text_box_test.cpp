#include <gtest/gtest.h>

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

  static TestTextBox* CreateForTest(Widget* parent, std::string_view text) {
    auto box = std::make_unique<TestTextBox>(WB_TEXTBOX_SINGLELINE);
    box->Initialize(parent, Rect(0, 0, 200, 30));
    box->SetText(text);
    TestTextBox* raw = box.get();
    parent->AddChild(std::move(box));
    return raw;
  }

  void CallSelectWord(int32_t index) { SelectWord(index); }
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

}  // namespace
}  // namespace gui
