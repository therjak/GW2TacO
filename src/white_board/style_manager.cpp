module;
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/base/logger.h"
#include "src/base/string_format.h"

module whiteboard;

import :gui_item;
import :style_manager;

namespace gui {

StyleManager::StyleManager() = default;

StyleManager::~StyleManager() = default;

void StyleManager::ParseDeclarations(std::string_view s,
                                     DeclarationList* dRuleset) {
  auto propertiesArr = Split(s, ";");
  for (const auto& p : propertiesArr) {
    auto prop = Split(p, ":");
    if (prop.size() != static_cast<size_t>(2)) continue;
    std::string key(Trim(prop[0]));
    std::string value(Trim(prop[1]));
    dRuleset->emplace_back(std::move(key), std::move(value));
  }
}

bool StyleManager::ParseStyleData(std::string_view s) {
  size_t nPos = 0;
  std::string style(s);
  while ((nPos = style.find("/*", nPos)) != std::string::npos) {
    const size_t nEnd = style.find("*/", nPos + 2);
    if (nEnd == std::string::npos) {
      style.erase(nPos);
      break;
    }

    style.erase(nPos, nEnd + 2 - nPos);
  }

  auto rules = Split(style, "}");
  for (const auto& r : rules) {
    auto properties = Split(r, "{");
    if (properties.size() != 2) continue;

    DeclarationList dRuleset;
    ParseDeclarations(properties[1], &dRuleset);

    auto selectors = Split(properties[0], ",");
    for (const auto& sel : selectors) {
      std::string selector(Trim(sel));
      if (selector.empty()) continue;
      rules_.push_back(StyleRule{std::move(selector), dRuleset});
    }
  }
  return true;
}

void StyleManager::Reset() { rules_.clear(); }

void StyleManager::CollectElementsBySimpleSelector(
    Widget* pItem, std::vector<Widget*>* itemset, std::string_view selector,
    bool bIncludeRoot, std::unordered_set<Widget*>* visited) {
  if (!pItem || !itemset) return;
  if (bIncludeRoot) {
    if (visited && !visited->insert(pItem).second) return;
    if (pItem->IsFitForSelector(selector)) {
      itemset->emplace_back(pItem);
    }
  }

  for (unsigned int i = 0; i < pItem->NumChildren(); i++) {
    CollectElementsBySimpleSelector(pItem->GetChild(i), itemset, selector, true,
                                    visited);
  }
}

std::vector<Widget*> StyleManager::GetElementsBySelector(
    Widget* pRootItem, std::string_view selector) {
  std::vector<Widget*> result;
  if (!pRootItem) return result;
  auto components = SplitByWhitespace(selector);
  if (components.empty()) return result;

  result.emplace_back(pRootItem);
  for (size_t i = 0; i < components.size(); i++) {
    std::vector<Widget*> narrowResult;
    std::unordered_set<Widget*> visited;
    for (Widget* r : result) {
      if (i > 0 && visited.contains(r)) continue;
      CollectElementsBySimpleSelector(r, &narrowResult, components[i], i == 0,
                                      &visited);
    }
    result = std::move(narrowResult);
    if (result.empty()) break;
  }

  return result;
}

void StyleManager::ApplyStyles(Widget* pRootItem) {
  if (!pRootItem) return;
  for (const auto& r : rules_) {
    if (r.selector.empty()) continue;
    auto PseudoTags = Split(r.selector, ":");
    if (PseudoTags.empty()) continue;
    if (r.selector[0] == ':') {
      PseudoTags.insert(PseudoTags.begin(), "*");
    }
    std::vector<Widget*> items =
        GetElementsBySelector(pRootItem, PseudoTags[0]);

    for (auto& item : items) {
      for (const auto& ry : r.declarations) {
        if (!item->ApplyStyle(ry.first, ry.second, PseudoTags)) {
          Log_Dbg("[css] rule {:s} was not handled by item '{:s}' #{:s} .{:s}",
                  ry.first, item->GetType(), item->GetID(),
                  item->GetClassString());
        }
      }
    }
  }
}

void StyleManager::ApplyStylesFromDeclarations(Widget* pRootItem,
                                               std::string_view sDeclarations) {
  if (!pRootItem) return;
  DeclarationList dRuleset;
  ParseDeclarations(sDeclarations, &dRuleset);

  for (const auto& r : dRuleset) {
    auto PseudoTags = Split(r.first, ":");

    if (!pRootItem->ApplyStyle(r.first, r.second, PseudoTags)) {
      Log_Dbg("[css] rule '{:s}' was not handled by item '{:s}' #{:s} .{:s}",
              r.first, pRootItem->GetType(), pRootItem->GetID(),
              pRootItem->GetClassString());
    }
  }
}

}  // namespace gui
