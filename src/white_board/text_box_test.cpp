#include <gtest/gtest.h>
#include <windows.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

  void InitHeadlessAtlas(int32_t width = 64, int32_t height = 64) {
    SetAtlas(std::make_unique<Atlas>(width, height));
  }

  void DispatchPendingMessages() { ProcessPendingMessages(); }

  void SetMockClipboard(std::string text) {
    use_mock_clipboard_ = true;
    mock_clipboard_ = std::move(text);
  }

  bool SetClipboardText(std::string_view text) override {
    if (use_mock_clipboard_) {
      mock_clipboard_ = std::string(text);
      return true;
    }
    return Application::SetClipboardText(text);
  }

  const std::string& mock_clipboard() const { return mock_clipboard_; }

  bool GetClipboardText(std::string& out) override {
    if (use_mock_clipboard_) {
      out = mock_clipboard_;
      return true;
    }
    return Application::GetClipboardText(out);
  }

 private:
  bool use_mock_clipboard_ = false;
  std::string mock_clipboard_;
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
  void CallRemoveText(int32_t pos, int32_t length, int32_t cursor_after) {
    RemoveText(pos, length, cursor_after);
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

TEST(TextBoxTest, NullFontHandlesMouseWheelPageKeysAndEndKeySafely) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box =
      TestTextBox::CreateForTest(app.GetRoot(), "first line\nsecond line", 0);
  box->SetFocus();
  box->SetCursorPos(0, false);

  // Must not dereference null Font* on wheel or page navigation.
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_MOUSEWHEEL, box->GetGuid(), 1)));
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_KEYDOWN, box->GetGuid(), Message::keyboard{VK_PRIOR, 0})));
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_KEYDOWN, box->GetGuid(), Message::keyboard{VK_NEXT, 0})));

  // Shift+End selects cleanly to the end of the first line.
  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(),
      Message::keyboard{VK_END, WB_KBSTATE_SHIFT})));
  EXPECT_EQ(box->GetSelectedText(), "first line");
}

TEST(TextBoxTest, CutRespectsDisableCopyAndReplaceUndoRedoAreAtomic) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  // WB_TEXTBOX_DISABLECOPY must prevent Ctrl+X from deleting selected text.
  TestTextBox* locked = TestTextBox::CreateForTest(
      app.GetRoot(), "secret", WB_TEXTBOX_SINGLELINE | WB_TEXTBOX_DISABLECOPY);
  locked->SetFocus();
  locked->SetSelection(0, 6);
  EXPECT_TRUE(locked->DispatchMessage(Message(
      &app, WBM_KEYDOWN, locked->GetGuid(),
      Message::keyboard{'X', WB_KBSTATE_CTRL})));
  EXPECT_EQ(locked->GetText(), "secret");

  // Replacing a selection via WBM_CHAR must undo and redo atomically.
  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "hello world");
  box->SetFocus();
  box->SetCursorPos(6, false);
  box->SetCursorPos(11, true);
  ASSERT_EQ(box->GetSelectedText(), "world");

  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{'!', 0})));
  EXPECT_EQ(box->GetText(), "hello !");

  // Single Ctrl+Z restores "hello world" and its selection.
  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(),
      Message::keyboard{'Z', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetText(), "hello world");
  EXPECT_EQ(box->GetSelectedText(), "world");

  // Single Ctrl+Y reapplies the replacement to "hello !".
  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(),
      Message::keyboard{'Y', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetText(), "hello !");
}

TEST(TextBoxTest, SelectAllBackspaceDeleteAndCursorNavigationWork) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "abcdef");
  box->SetFocus();

  // Ctrl+A selects the entire text.
  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(),
      Message::keyboard{'A', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetSelectedText(), "abcdef");

  // Home moves cursor to start and clears selection; Right steps to index 1.
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_KEYDOWN, box->GetGuid(), Message::keyboard{VK_HOME, 0})));
  EXPECT_EQ(box->GetSelectedText(), "");
  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(), Message::keyboard{VK_RIGHT, 0})));

  // Delete removes 'b', Backspace (via WBM_CHAR) removes 'a'.
  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(), Message::keyboard{VK_DELETE, 0})));
  EXPECT_EQ(box->GetText(), "acdef");
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{VK_BACK, 0})));
  EXPECT_EQ(box->GetText(), "cdef");

  // Valid SetSelection orders reversed endpoints cleanly.
  box->SetSelection(3, 1);
  EXPECT_EQ(box->GetSelectionStart(), 1);
  EXPECT_EQ(box->GetSelectionEnd(), 3);
  EXPECT_EQ(box->GetSelectedText(), "de");
}

TEST(TextBoxTest,
     Utf8CursorMovementDeletionAndWordSelectionPreserveCodepointBoundaries) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  // "a" (1) + "é" (2) + "★" (3) + "😀" (4) + "z" (1) = 11 bytes.
  TestTextBox* box = TestTextBox::CreateForTest(
      app.GetRoot(), "a\xC3\xA9\xE2\x98\x85\xF0\x9F\x98\x80z");
  box->SetFocus();
  box->SetCursorPos(0, false);

  const int32_t expected_offsets[] = {1, 3, 6, 10, 11};
  for (int32_t expected : expected_offsets) {
    EXPECT_TRUE(box->DispatchMessage(Message(
        &app, WBM_KEYDOWN, box->GetGuid(), Message::keyboard{VK_RIGHT, 0})));
    EXPECT_EQ(box->GetSelectionStart(), expected);
  }

  const int32_t reverse_offsets[] = {10, 6, 3, 1, 0};
  for (int32_t expected : reverse_offsets) {
    EXPECT_TRUE(box->DispatchMessage(Message(
        &app, WBM_KEYDOWN, box->GetGuid(), Message::keyboard{VK_LEFT, 0})));
    EXPECT_EQ(box->GetSelectionStart(), expected);
  }

  // Delete at index 1 removes the entire 2-byte 'é'.
  box->SetCursorPos(1, false);
  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(), Message::keyboard{VK_DELETE, 0})));
  EXPECT_EQ(box->GetText(), "a\xE2\x98\x85\xF0\x9F\x98\x80z");

  // Backspace right before 'z' removes the entire 4-byte emoji.
  box->SetCursorPos(8, false);
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{VK_BACK, 0})));
  EXPECT_EQ(box->GetText(), "a\xE2\x98\x85z");

  // SelectWord selects multi-byte UTF-8 words intact.
  box->SetText("caf\xC3\xA9 \xE2\x98\x85");
  box->CallSelectWord(4);  // mid-codepoint byte of 'é'
  EXPECT_EQ(box->GetSelectedText(), "caf\xC3\xA9");
  box->CallSelectWord(6);
  EXPECT_EQ(box->GetSelectedText(), "\xE2\x98\x85");
}

TEST(TextBoxTest, Utf8GlyphWidthCalculationUsesDecodedCodepoints) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();
  app.InitHeadlessAtlas();

  FontDescription desc;
  std::vector<uint8_t> image(32 * 32 * 4, 0xFF);
  std::string fnt =
      "info face=\"Test\" size=16\n"
      "common lineHeight=16 base=12\n"
      "char id=32 x=0 y=0 width=2 height=2 xoffset=0 yoffset=0 xadvance=5\n"
      "char id=233 x=4 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=14\n"
      "char id=9733 x=10 y=0 width=4 height=4 xoffset=0 yoffset=0 xadvance=18\n";
  ASSERT_TRUE(desc.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt.data()),
                                  static_cast<int32_t>(fnt.size()),
                                  image.data(), 32, 32));
  ASSERT_TRUE(app.InitFont("default", &desc));

  TestTextBox* box =
      TestTextBox::CreateForTest(app.GetRoot(), "\xC3\xA9\xE2\x98\x85", 0);
  int32_t min_scroll = 0;
  int32_t max_scroll = 0;
  int32_t view_size = 0;
  box->GetHScrollbarParameters(&min_scroll, &max_scroll, &view_size);
  EXPECT_EQ(max_scroll, 32);
}

TEST(TextBoxTest, SetSelectionClampsOutOfBoundsAndNegativeRangesSafely) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "hello");

  box->SetSelection(100, 200);
  EXPECT_EQ(box->GetSelectionStart(), 5);
  EXPECT_EQ(box->GetSelectionEnd(), 5);
  EXPECT_EQ(box->GetSelectedText(), "");

  box->SetSelection(-10, -5);
  EXPECT_EQ(box->GetSelectionStart(), 0);
  EXPECT_EQ(box->GetSelectionEnd(), 0);
  EXPECT_EQ(box->GetSelectedText(), "");

  box->SetSelection(-5, 100);
  EXPECT_EQ(box->GetSelectionStart(), 0);
  EXPECT_EQ(box->GetSelectionEnd(), 5);
  EXPECT_EQ(box->GetSelectedText(), "hello");
}

TEST(TextBoxTest, RepositionPreservesActiveSelection) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "hello world");
  box->SetSelection(6, 11);
  ASSERT_EQ(box->GetSelectedText(), "world");

  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_REPOSITION, box->GetGuid(), Rect(20, 30, 260, 70), true, true)));
  EXPECT_EQ(box->GetSelectionStart(), 6);
  EXPECT_EQ(box->GetSelectionEnd(), 11);
  EXPECT_EQ(box->GetSelectedText(), "world");
}

TEST(TextBoxTest, NoSelectionFlagBlocksAllSelectionCreation) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(
      app.GetRoot(), "hello world",
      WB_TEXTBOX_SINGLELINE | WB_TEXTBOX_NOSELECTION);
  box->SetFocus();
  box->SetCursorPos(5, false);

  // Ctrl+A, Shift+Right, Shift+End, SelectWord, and SetSelection must all
  // keep selection empty.
  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(),
      Message::keyboard{'A', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetSelectedText(), "");

  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(),
      Message::keyboard{VK_RIGHT, WB_KBSTATE_SHIFT})));
  EXPECT_EQ(box->GetSelectedText(), "");

  EXPECT_TRUE(box->DispatchMessage(Message(
      &app, WBM_KEYDOWN, box->GetGuid(),
      Message::keyboard{VK_END, WB_KBSTATE_SHIFT})));
  EXPECT_EQ(box->GetSelectedText(), "");

  box->CallSelectWord(0);
  EXPECT_EQ(box->GetSelectedText(), "");

  box->SetSelection(0, 5);
  EXPECT_EQ(box->GetSelectedText(), "");

  // Backspace deletes only the single character before cursor, not a hidden
  // selection.
  box->SetCursorPos(5, false);
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{VK_BACK, 0})));
  EXPECT_EQ(box->GetText(), "hell world");
}

TEST(TextBoxTest, FactoryParsesBooleanFlagsWithoutBitmaskCorruption) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  ASSERT_TRUE(app.LoadXMLLayout(R"(
    <guidescriptor>
      <gui id="tb_layout">
        <textbox id="tb_pos" singleline="2" text="hello" />
        <textbox id="tb_neg" singleline="-1" text="world" />
        <textbox id="tb_nosel" singleline="1" selection="0" text="locked" />
      </gui>
    </guidescriptor>
  )"));
  ASSERT_TRUE(app.GenerateGUI(app.GetRoot(), "tb_layout"));

  auto* tb_pos =
      dynamic_cast<TextBox*>(app.GetRoot()->FindChildByID("tb_pos"));
  auto* tb_neg =
      dynamic_cast<TextBox*>(app.GetRoot()->FindChildByID("tb_neg"));
  auto* tb_nosel =
      dynamic_cast<TextBox*>(app.GetRoot()->FindChildByID("tb_nosel"));
  ASSERT_NE(tb_pos, nullptr);
  ASSERT_NE(tb_neg, nullptr);
  ASSERT_NE(tb_nosel, nullptr);

  // Non-0/1 singleline values must set WB_TEXTBOX_SINGLELINE without spilling
  // into WB_TEXTBOX_NOSELECTION or other flag bits.
  EXPECT_FALSE(tb_pos->IsHScrollbarEnabled());
  EXPECT_FALSE(tb_pos->IsVScrollbarEnabled());
  tb_pos->SetSelection(0, 5);
  EXPECT_EQ(tb_pos->GetSelectedText(), "hello");

  EXPECT_FALSE(tb_neg->IsHScrollbarEnabled());
  EXPECT_FALSE(tb_neg->IsVScrollbarEnabled());
  tb_neg->SetSelection(0, 5);
  EXPECT_EQ(tb_neg->GetSelectedText(), "world");

  tb_nosel->SetSelection(0, 6);
  EXPECT_EQ(tb_nosel->GetSelectedText(), "");
}

TEST(TextBoxTest,
     CharMessageCombinesUtf16SurrogatePairsAndResetsOnFocusLoss) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "");
  box->SetFocus();

  // Unpaired low surrogate is ignored.
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{0xDE00, 0})));
  EXPECT_EQ(box->GetText(), "");

  // Valid UTF-16 surrogate pair for U+1F600 (0xD83D, 0xDE00) inserts 4-byte
  // UTF-8 sequence.
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{0xD83D, 0})));
  EXPECT_EQ(box->GetText(), "");
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{0xDE00, 0})));
  EXPECT_EQ(box->GetText(), "\xF0\x9F\x98\x80");

  // Pending high surrogate followed by normal character drops the orphaned high
  // surrogate and inserts the normal character.
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{0xD83D, 0})));
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{'!', 0})));
  EXPECT_EQ(box->GetText(), "\xF0\x9F\x98\x80!");

  // Focus loss clears any pending high surrogate so a later low surrogate is
  // not combined with it.
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{0xD83D, 0})));
  EXPECT_TRUE(
      box->DispatchMessage(Message(&app, WBM_FOCUSLOST, box->GetGuid())));
  box->SetFocus();
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_CHAR, box->GetGuid(), Message::keyboard{0xDE00, 0})));
  EXPECT_EQ(box->GetText(), "\xF0\x9F\x98\x80!");
}

TEST(TextBoxTest, InsertTextAndRemoveTextClampOutOfRangeBoundsSafely) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "hello");

  // Negative and past-end insert positions clamp to [0, size] without throwing.
  box->CallInsertText(-10, "A", 1, 1);
  EXPECT_EQ(box->GetText(), "Ahello");

  box->CallInsertText(999, "Z", 1, 999);
  EXPECT_EQ(box->GetText(), "AhelloZ");

  // Negative length in RemoveText must be a no-op (must not erase to end).
  box->CallRemoveText(1, -5, 1);
  EXPECT_EQ(box->GetText(), "AhelloZ");

  // Past-end position in RemoveText must be a no-op without throwing.
  box->CallRemoveText(999, 5, 0);
  EXPECT_EQ(box->GetText(), "AhelloZ");

  // Negative position clamps to 0; oversized length clamps to remaining size.
  box->CallRemoveText(-5, 1, 0);
  EXPECT_EQ(box->GetText(), "helloZ");

  box->CallRemoveText(5, 100, 5);
  EXPECT_EQ(box->GetText(), "hello");
}

TEST(TextBoxTest, EmptyInsertAndPasteDoNotPolluteUndoHistory) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "abc",
                                                WB_TEXTBOX_SINGLELINE);
  box->SetFocus();
  box->CallInsertText(3, "d", 1, 4);
  EXPECT_EQ(box->GetText(), "abcd");

  // Empty InsertText and empty/newline-only Paste must not push no-op history
  // entries.
  box->CallInsertText(4, "", 0, 4);
  app.SetMockClipboard("\r\n");
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_KEYDOWN, box->GetGuid(),
              Message::keyboard{'V', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetText(), "abcd");

  // A single Undo must immediately revert "d" (not a no-op entry).
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_KEYDOWN, box->GetGuid(),
              Message::keyboard{'Z', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetText(), "abc");

  // Pasting empty text over a selection removes the selection without merging
  // into the earlier edit.
  box->CallInsertText(3, "d", 1, 4);
  box->SetSelection(2, 4);
  app.SetMockClipboard("");
  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_KEYDOWN, box->GetGuid(),
              Message::keyboard{'V', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetText(), "ab");

  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_KEYDOWN, box->GetGuid(),
              Message::keyboard{'Z', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetText(), "abcd");
}

TEST(TextBoxTest, SetTextAndUndoRespectNoSelectionFlag) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(
      app.GetRoot(), "old", WB_TEXTBOX_SINGLELINE | WB_TEXTBOX_NOSELECTION);
  box->SetFocus();

  box->SetText("new", /*EnableUndo=*/true);
  EXPECT_EQ(box->GetText(), "new");
  EXPECT_EQ(box->GetSelectionStart(), box->GetSelectionEnd());

  EXPECT_TRUE(box->DispatchMessage(
      Message(&app, WBM_KEYDOWN, box->GetGuid(),
              Message::keyboard{'Z', WB_KBSTATE_CTRL})));
  EXPECT_EQ(box->GetText(), "old");
  EXPECT_EQ(box->GetSelectionStart(), box->GetSelectionEnd());
}

TEST(TextBoxTest, DetachedTextBoxHandlesInputAndClipboardWithoutApplication) {
  TestTextBox box(WB_TEXTBOX_SINGLELINE);
  box.Initialize(nullptr, Rect(0, 0, 200, 40));
  box.SetText("hello");
  box.SetFocus();
  box.SetSelection(0, 5);

  box.DispatchMessage(
      Message(nullptr, WBM_KEYDOWN, box.GetGuid(),
              Message::keyboard{'C', WB_KBSTATE_CTRL}));
  box.DispatchMessage(
      Message(nullptr, WBM_KEYDOWN, box.GetGuid(),
              Message::keyboard{'V', WB_KBSTATE_CTRL}));
  box.DispatchMessage(Message(nullptr, WBM_LEFTBUTTONUP, box.GetGuid(), 5, 5));
  box.DispatchMessage(
      Message(nullptr, WBM_KEYDOWN, box.GetGuid(),
              Message::keyboard{VK_RETURN, 0}));
  box.SetFocus();
  box.DispatchMessage(
      Message(nullptr, WBM_KEYDOWN, box.GetGuid(),
              Message::keyboard{VK_ESCAPE, 0}));
  EXPECT_EQ(box.GetText(), "hello");
}

TEST(TextBoxTest, LeftButtonUpOnlyReleasesOwnMouseCapture) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();

  TestTextBox* box = TestTextBox::CreateForTest(app.GetRoot(), "hello");
  Widget* other = Label::Create(app.GetRoot(), Rect(0, 50, 100, 80), "other");

  app.SetCapture(other);
  ASSERT_EQ(app.GetMouseCaptureItem(), other);

  box->DispatchMessage(Message(&app, WBM_LEFTBUTTONUP, box->GetGuid(), 5, 5));
  EXPECT_EQ(app.GetMouseCaptureItem(), other);

  app.SetCapture(box);
  ASSERT_EQ(app.GetMouseCaptureItem(), box);

  box->DispatchMessage(Message(&app, WBM_LEFTBUTTONUP, box->GetGuid(), 5, 5));
  EXPECT_EQ(app.GetMouseCaptureItem(), nullptr);
}

TEST(TextBoxTest, PasswordModeBlocksCopyAndCut) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();
  app.SetMockClipboard("original_clip");

  TestTextBox* box = TestTextBox::CreateForTest(
      app.GetRoot(), "s3cr3t", WB_TEXTBOX_SINGLELINE | WB_TEXTBOX_PASSWORD);
  box->SetFocus();
  box->SetSelection(0, 6);

  box->DispatchMessage(Message(&app, WBM_KEYDOWN, box->GetGuid(),
                               Message::keyboard{'C', WB_KBSTATE_CTRL}));
  EXPECT_EQ(app.mock_clipboard(), "original_clip");

  box->DispatchMessage(Message(&app, WBM_KEYDOWN, box->GetGuid(),
                               Message::keyboard{'X', WB_KBSTATE_CTRL}));
  EXPECT_EQ(app.mock_clipboard(), "original_clip");
  EXPECT_EQ(box->GetText(), "s3cr3t");
}

TEST(TextBoxTest, SingleLineSetTextStripsNewlinesAndUpperPaddingClickMapsX) {
  TestTextBoxApplication app;
  app.InitHeadlessRoot();
  app.InitHeadlessAtlas(128, 128);

  // Build a simple fixed-width font (10px advance, 12px line height).
  constexpr int32_t kRes = 64;
  std::vector<uint8_t> image(kRes * kRes * 4, 255);
  std::string fnt =
      "info face=\"Mono\" size=12\n"
      "common lineHeight=12 base=10\n"
      "char id=97 x=0 y=0 width=8 height=10 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=98 x=8 y=0 width=8 height=10 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=99 x=16 y=0 width=8 height=10 xoffset=0 yoffset=0 xadvance=10\n"
      "char id=100 x=24 y=0 width=8 height=10 xoffset=0 yoffset=0 xadvance=10\n";
  FontDescription desc;
  ASSERT_TRUE(desc.LoadBMFontText(reinterpret_cast<uint8_t*>(fnt.data()),
                                  static_cast<int32_t>(fnt.size()),
                                  image.data(), kRes, kRes));
  ASSERT_TRUE(app.InitFont("mono", &desc));
  ASSERT_TRUE(app.SetDefaultFont("mono"));

  auto box_owner = std::make_unique<TestTextBox>(WB_TEXTBOX_SINGLELINE);
  // Height 60 with 12px font -> Offset.y = 24 (top padding y in [0, 24)).
  box_owner->Initialize(app.GetRoot(), Rect(0, 0, 200, 60));
  TestTextBox* box = box_owner.get();
  app.GetRoot()->AddChild(std::move(box_owner));

  // Single-line SetText must strip both '\r' and '\n'.
  box->SetText("ab\r\ncd", /*EnableUndo=*/false);
  EXPECT_EQ(box->GetText(), "abcd");

  box->SetText("a\nb\rc\nd", /*EnableUndo=*/true);
  EXPECT_EQ(box->GetText(), "abcd");

  // Clicking in upper padding (y = 2 < Offset.y = 24) at x = 25 (3rd glyph 'c')
  // must map to column 2 rather than short-circuiting to 0.
  app.Send(Message(&app, WBM_MOUSEMOVE, 0, 25, 2));
  app.Send(Message(&app, WBM_LEFTBUTTONDOWN, 0, 25, 2));
  app.Send(Message(&app, WBM_LEFTBUTTONUP, 0, 25, 2));
  app.DispatchPendingMessages();
  EXPECT_EQ(box->GetSelectionStart(), 2);
  EXPECT_EQ(box->GetSelectionEnd(), 2);
}

}  // namespace
}  // namespace gui
