module;
#include <array>
#include <cstdint>
#include <string_view>
#include <variant>

export module whiteboard:message;

import :gui_item;
import :message_enum;
import math;

export namespace gui {

class Application;

class Message final {
 public:
  struct reposition {
    math::Rect rectangle;
    bool moved = false;
    bool resized = false;
  };
  struct keyboard {
    int32_t key = 0;
    int32_t keyboard_state = 0;
  };
  struct menucontext {
    int32_t item = 0;
    WBGUID menu = 0;
  };

  Message();
  Message(Application* App, MessageType Message, WBGUID Target);
  Message(Application* App, MessageType Message, WBGUID Target, int32_t x);
  Message(Application* App, MessageType Message, WBGUID Target, int32_t x,
          int32_t y);
  Message(Application* App, MessageType Message, WBGUID Target, keyboard&& kb);
  Message(Application* App, MessageType Message, WBGUID Target,
          menucontext&& mc);
  Message(Application* App, MessageType Message, WBGUID Target,
          const math::Rect rec, bool moved, bool resized);
  Message(const Message&) = default;
  Message(Message&&) = default;
  Message& operator=(const Message&) = default;
  Message& operator=(Message&&) = default;
  ~Message() = default;

  MessageType Get() const { return message_; }
  [[nodiscard]] WBGUID GetTarget() const { return target_; }

  // WBM_CONTENTOFFSETCHANGE, yes, this is x,y but really?
  // WBM_{anything mouse button related}
  [[nodiscard]] math::Point GetPosition() const {
    auto& pos = std::get<std::array<int32_t, 2>>(data_);
    return math::Point(pos[0], pos[1]);
  }
  [[nodiscard]] int32_t Data() const { return std::get<int32_t>(data_); }

  // WBM_REPOSITION
  [[nodiscard]] math::Rect Rectangle() const {
    return std::get<reposition>(data_).rectangle;
  };
  // WBM_REPOSITION
  [[nodiscard]] bool Moved() const {
    return std::get<reposition>(data_).moved;
  };
  // WBM_REPOSITION
  [[nodiscard]] bool Resized() const {
    return std::get<reposition>(data_).resized;
  };

  // WBM_KEYDOWN, WBM_KEYUP, WBM_CHAR
  [[nodiscard]] int32_t Key() const { return std::get<keyboard>(data_).key; };
  // WBM_KEYDOWN, WBM_KEYUP, WBM_CHAR
  [[nodiscard]] int32_t KeyboardState() const {
    return std::get<keyboard>(data_).keyboard_state;
  };
  // WBM_REBUILDCONTEXTITEM
  [[nodiscard]] menucontext MenuContext() const {
    return std::get<menucontext>(data_);
  }

  bool IsTargetID(std::string_view Name);
  std::string_view GetTargetID();

  bool IsMouseMessage();

 private:
  Application* app_;
  MessageType message_;
  WBGUID target_;
  std::variant<std::monostate, reposition, std::array<int32_t, 2>, int32_t,
               keyboard, menucontext>
      data_;
};

}  // namespace gui
