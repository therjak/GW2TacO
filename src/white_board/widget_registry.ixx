module;

#include <tchar.h>

#include <memory>
#include <unordered_map>
#include <vector>

export module whiteboard:widget_registry;

import :gui_item;
import :input_router;
import :root;
import math;

namespace gui {

class Application;

class WidgetRegistry {
 public:
  WidgetRegistry() = default;
  ~WidgetRegistry();
  WidgetRegistry(const WidgetRegistry&) = delete;
  WidgetRegistry& operator=(const WidgetRegistry&) = delete;

  void SetRoot(std::unique_ptr<Root> root, Application* owner);
  [[nodiscard]] Root* GetRoot() const { return root_.get(); }

  [[nodiscard]] Widget* FindItemByGuid(WBGUID guid,
                                       const TCHAR* type = nullptr) const;
  [[nodiscard]] Widget* ResolveItem(WBGUID guid) const;

  // Each returns true when the caller should request a hover update.
  [[nodiscard]] bool RegisterItem(Widget* item, const math::Point& mouse_pos);
  [[nodiscard]] bool UnRegisterItem(Widget* item, InputRouter* router,
                                    const math::Point& mouse_pos);
  [[nodiscard]] bool UnRegisterSubtree(Widget* item, Widget* surviving_parent,
                                       InputRouter* router,
                                       const math::Point& mouse_pos);
  [[nodiscard]] bool AddToTrash(std::unique_ptr<Widget> item,
                                InputRouter* router,
                                const math::Point& mouse_pos);

  void CleanTrash();
  void Clear();

 private:
  std::unordered_map<WBGUID, Widget*> items_;
  std::vector<std::unique_ptr<Widget>> trash_;
  std::unique_ptr<Root> root_;
};

}  // namespace gui
