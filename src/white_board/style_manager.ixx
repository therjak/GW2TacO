module;
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

export module whiteboard:style_manager;

import :gui_item;
import :style_parser;
import string_hash;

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

  using RuleIndexMap = std::unordered_map<std::string, std::vector<size_t>,
                                          base::TransparentStringHash,
                                          std::equal_to<>>;

  void IndexRule(size_t rule_idx);
  static bool MatchesAncestors(const Widget* widget,
                               const Widget* root_boundary,
                               const std::vector<std::string>& components);
  void ApplyStylesRecursive(Widget* widget, const Widget* root_boundary,
                            std::vector<size_t>& candidates,
                            std::vector<std::string_view>& type_names) const;

  static bool ParseSelector(std::string_view selector, ParsedSelector* out);
  static void ParseDeclarations(std::string_view s, DeclarationList* dRuleset);
  static std::vector<Widget*> GetElementsByComponents(
      Widget* pRootItem, const std::vector<std::string>& components);
  static void CollectElementsBySimpleSelector(
      Widget* pItem, std::vector<Widget*>* itemset, std::string_view selector,
      bool bIncludeRoot, std::unordered_set<Widget*>* visited);

  std::vector<StyleRule> rules_;
  RuleIndexMap id_rules_;
  RuleIndexMap class_rules_;
  RuleIndexMap tag_rules_;
  std::vector<size_t> universal_rules_;
};

}  // namespace gui
