module;
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module whiteboard:style_manager;

import :gui_item;

export namespace gui {

class StyleManager {
 public:
  StyleManager();
  ~StyleManager();
  void Reset();
  bool ParseStyleData(std::string_view s);

  void ApplyStyles(Widget* pRootItem);

  static std::vector<Widget*> GetElementsBySelector(Widget* pRootItem,
                                                    std::string_view selector);
  static void ApplyStylesFromDeclarations(Widget* pRootItem,
                                          std::string_view sDeclarations);

 private:
  using DeclarationList = std::vector<std::pair<std::string, std::string>>;

  struct StyleRule {
    std::string selector;
    DeclarationList declarations;
  };

  static void ParseDeclarations(std::string_view s, DeclarationList* dRuleset);
  static void CollectElementsBySimpleSelector(Widget* pItem,
                                              std::vector<Widget*>* itemset,
                                              std::string_view selector,
                                              bool bIncludeRoot);

  std::vector<StyleRule> rules_;
};

}  // namespace gui
