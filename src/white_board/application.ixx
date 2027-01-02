module;

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "src/base/color.h"
#include "src/base/ring_buffer.h"
#include "src/core2/window_handler.h"

export module whiteboard:application;

import :draw_api;
import :font;
import :gui_item;
import :input_router;
import :message;
import :root;
import :style_manager;
import math;
import string_hash;
import xml;

export namespace gui {

typedef Widget*(__cdecl* FactoryCallback)(Widget* Root, const xml::XMLNode& node,
                                          const math::Rect& Pos);

class Application : public renderer::WindowHandlerPlatform {
  friend class InputRouter;
  friend class Widget;

 public:
  Application();
  ~Application() override;
  Application(const Application&) = delete;
  Application& operator=(const Application&) = delete;
  Application(Application&&) = delete;
  Application& operator=(Application&&) = delete;
  bool Initialize(const renderer::WindowParameters& WindowParams) override;

  Widget* GetRoot() const;
  Widget* GetFocusItem() const;
  void SetFocusedItem(Widget* item);
  bool HandleMessages() override;
  virtual bool IsDone() const { return done_; }
  virtual void SetDone(bool d);
  virtual void Display();
  virtual void Display(DrawAPI* DrawAPI);

  void RegisterItem(Widget* Item);
  void UnRegisterItem(Widget* Item);
  void UnRegisterSubtree(Widget* Item, Widget* surviving_parent = nullptr);
  Widget* FindItemByGuid(WBGUID Guid, const TCHAR* type = nullptr) const;

  template <typename... Args>
  Widget* FindItemByGuids(WBGUID Guid, Args... args) const {
    if constexpr (sizeof...(Args) == 0) {
      return FindItemByGuid(Guid);
    } else {
      Widget* item = nullptr;
      ((item = FindItemByGuid(Guid, args), item != nullptr) || ...);
      return item;
    }
  }

  virtual void Send(const Message& message);
  Widget* SetCapture(Widget* Capturer);
  bool ReleaseCapture();

  Widget* GetMouseItem() const;
  Widget* GetMouseCaptureItem() const;
  void RequestHoverUpdate();

  bool InitFont(std::string_view FontName, FontDescription* Font);
  Font* GetFont(std::string_view FontName) const;
  Font* GetDefaultFont() const;
  bool SetDefaultFont(std::string_view FontName);
  // Must be called on the UI thread; marks the subtree for deletion,
  // unregisters it from the application, and defers destruction until
  // CleanTrash().
  void AddToTrash(std::unique_ptr<Widget> item);

  bool GetCtrlState() const { return input_router_.GetCtrlState(); }
  bool GetAltState() const { return input_router_.GetAltState(); }
  bool GetShiftState() const { return input_router_.GetShiftState(); }
  bool GetLeftButtonState() const { return input_router_.GetLeftButtonState(); }
  bool GetRightButtonState() const {
    return input_router_.GetRightButtonState();
  }
  bool GetMiddleButtonState() const {
    return input_router_.GetMiddleButtonState();
  }

  bool LoadXMLLayout(std::string_view XML);
  bool LoadXMLLayoutFromFile(std::string_view FileName);
  bool LoadCSS(std::string_view CSS, bool ResetStyleManager = true);
  bool LoadCSSFromFile(std::string_view FileName,
                       bool ResetStyleManager = true);
  bool GenerateGUI(Widget* Root, std::string_view Layout);
  bool GenerateGUITemplate(Widget* Root, std::string_view Layout,
                           std::string_view TemplateID);
  bool LoadSkin(std::string_view XML, std::span<const int> enabled_glyphs = {});
  bool LoadSkinFromFile(std::string_view FileName,
                        std::span<const int> enabled_glyphs = {});

  Atlas* GetAtlas() const;
  Skin* GetSkin() const;

  void ApplyStyle(Widget* Target);
  void ReApplyStyle();

  void RegisterUIFactoryCallback(std::string_view ElementName,
                                 FactoryCallback FactoryCallback);

  virtual void TakeScreenshot();
  static int32_t ParseScreenshotIndex(std::string_view file_name,
                                      std::string_view prefix);
  void SetScreenshotName(std::string_view s) { screen_shot_name_ = s; }

  void SetVSync(bool vs) { vsync_ = vs; }
  void SetClearColor(Color color) { clear_color_ = color; }

  float GetFrameRate() const;
  int32_t GetInitialKeyboardDelay() const;
  int32_t GetKeyboardRepeatTime() const;

  void HandleResize() override;

  LRESULT InjectMessage(UINT uMsg, WPARAM wParam, LPARAM lParam);

 protected:
  LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam) override;
  virtual void UpdateMouseItem();
  void ProcessPendingMessages();
  void RecordFrameTime(int32_t frame_time_ms);
  void CleanTrash();
  void SetRoot(std::unique_ptr<Root> root) {
    root_ = std::move(root);
    if (root_) root_->SetApplication(this);
  }
  void SetAtlas(std::unique_ptr<Atlas> atlas) { atlas_ = std::move(atlas); }

  std::unique_ptr<DrawAPI> draw_api_;

 private:
  Widget* ResolveItem(WBGUID guid) const;
  bool Initialize();
  void PollInputRepeat();
  void ReleaseOSMouseCapture();
  bool GenerateGUIFromXML(Widget* Root, xml::XMLDocument* doc);
  bool SendMessageToItem(const Message& Message, Widget* Target);
  void ProcessMessage(Message& message);
  Widget* GetItemUnderMouse(const math::Point& Point, MessageType w);

  virtual void UpdateControlKeyStates();  // update ctrl alt shift states
  virtual int32_t GetKeyboardState() const;
  bool ProcessGUIXML(Widget* Root, const xml::XMLNode& node);
  bool GenerateGUIFromXMLNode(Widget* Root, const xml::XMLNode& node,
                              math::Rect* Pos);
  bool GenerateGUITemplateFromXML(Widget* Root, xml::XMLDocument* doc,
                                  std::string_view TemplateID);
  Widget* GenerateUIItem(Widget* Root, const xml::XMLNode& node,
                         const math::Rect& Pos);

  RingBuffer<int32_t, 60> frame_times_;
  int32_t last_frame_time_;

  std::unordered_map<WBGUID, Widget*> items_;
  std::mutex message_buffer_mutex_;
  std::vector<Message> message_buffer_;
  std::vector<std::unique_ptr<Widget>> trash_;

  InputRouter input_router_;

  std::unique_ptr<Skin> skin_;
  std::unordered_map<std::string, std::unique_ptr<Font>,
                     base::TransparentStringHash, std::equal_to<>>
      fonts_;
  std::unique_ptr<Atlas> atlas_;
  std::unique_ptr<Root> root_;

  Font* default_font_;
  bool vsync_;
  bool destroying_ = false;
  bool hover_dirty_ = false;
  int32_t dispatch_depth_ = 0;
  bool screenshot_requested_ = false;
  std::string screen_shot_name_;
  std::unordered_map<std::string, std::unique_ptr<xml::XMLDocument>,
                     base::TransparentStringHash, std::equal_to<>>
      layout_repository_;
  StyleManager style_manager_;
  std::unordered_map<std::string, FactoryCallback, base::TransparentStringHash,
                     std::equal_to<>>
      factory_callbacks_;
  Color clear_color_ = Color(0, 0, 0, 255);
};

}  // namespace gui
