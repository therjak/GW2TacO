module;
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

export module whiteboard:style_manager;

import :gui_item;
import :style_parser;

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
  using DeclarationList = std::vector<ParsedDeclaration>;

  struct ParsedSelector {
    std::vector<std::string> components;
    std::vector<std::string> pseudo_tags;
  };

  struct StyleRule {
    ParsedSelector selector;
    DeclarationList declarations;
  };

  static bool ParseSelector(std::string_view selector, ParsedSelector* out);
  static void ParseDeclarations(std::string_view s, DeclarationList* dRuleset);
  static std::vector<Widget*> GetElementsByComponents(
      Widget* pRootItem, const std::vector<std::string>& components);
  static void CollectElementsBySimpleSelector(
      Widget* pItem, std::vector<Widget*>* itemset, std::string_view selector,
      bool bIncludeRoot, std::unordered_set<Widget*>* visited);

  std::vector<StyleRule> rules_;
};

}  // namespace gui
