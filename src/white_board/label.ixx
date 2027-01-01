module;

#include <cassert>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

export module whiteboard:label;

import :application;
import :css_item;
import :gui_item;

export namespace gui {

class Label : public GuiType<"label", Widget> {
 public:
  Label(std::string_view txt);
  static inline Label* Create(Widget* Parent, const math::Rect& Pos,
                              std::string_view txt = "") {
    if (!Parent) return nullptr;
    auto p = std::make_unique<Label>(txt);
    if (!p->Initialize(Parent, Pos)) return nullptr;
    Label* r = p.get();
    Parent->AddChild(std::move(p));
    return r;
  }
  ~Label() override;

  bool Initialize(Widget* Parent, const math::Rect& Position) override;

  [[nodiscard]] std::string GetText() const { return text_; }
  void SetText(std::string_view val);

  static Widget* Factory(Widget* Root, const xml::XMLNode& node,
                         const math::Rect& Pos);

  bool IsMouseTransparent(const math::Point& ClientSpacePoint,
                          MessageType message_type) override {
    return true;
  }
  math::Size GetContentSize() override;

 private:
  void OnDraw(DrawAPI* API) override;
  std::string text_;
};

}  // namespace gui
