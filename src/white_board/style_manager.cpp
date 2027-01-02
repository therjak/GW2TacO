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
import :style_parser;

namespace gui {

StyleManager::StyleManager() = default;

StyleManager::~StyleManager() = default;

bool StyleManager::ParseSelector(std::string_view selector,
                                 ParsedSelector* out) {
  if (selector.empty() || !out) return false;
  auto components = SplitByWhitespace(selector);
  if (components.empty()) return false;

  // Pseudo-classes are only supported on the final simple selector.
  for (size_t i = 0; i + 1 < components.size(); ++i) {
    if (components[i].find(':') != std::string::npos) {
      Log_Dbg("[css] unsupported ancestor pseudo-class in selector '{:s}'",
              selector);
      return false;
    }
  }

  auto pseudo_tags = Split(components.back(), ":");
  if (pseudo_tags.empty()) return false;
  if (components.back()[0] == ':') {
    pseudo_tags.insert(pseudo_tags.begin(), "*");
  }

  components.back() = pseudo_tags[0];

  std::string base_selector;
  for (const auto& comp : components) {
    if (!base_selector.empty()) base_selector.push_back(' ');
    base_selector.append(comp);
  }
  pseudo_tags[0] = std::move(base_selector);

  out->components = std::move(components);
  out->pseudo_tags = std::move(pseudo_tags);
  return true;
}

void StyleManager::ParseDeclarations(std::string_view s,
                                     DeclarationList* dRuleset) {
  auto properties_arr = Split(s, ";");
  for (const auto& p : properties_arr) {
    const size_t colon = p.find(':');
    if (colon == std::string_view::npos) continue;
    const std::string_view pv(p);
    const std::string_view key = Trim(pv.substr(0, colon));
    const std::string_view value = Trim(pv.substr(colon + 1));
    if (key.empty()) continue;
    dRuleset->push_back(ParseStyleDeclaration(key, value));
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
      const std::string_view selector = Trim(sel);
      ParsedSelector parsed_selector;
      if (!ParseSelector(selector, &parsed_selector)) continue;
      rules_.push_back(StyleRule{std::move(parsed_selector), dRuleset});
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

std::vector<Widget*> StyleManager::GetElementsByComponents(
    Widget* pRootItem, const std::vector<std::string>& components) {
  std::vector<Widget*> result;
  if (!pRootItem || components.empty()) return result;

  result.emplace_back(pRootItem);
  for (size_t i = 0; i < components.size(); i++) {
    std::vector<Widget*> narrow_result;
    std::unordered_set<Widget*> visited;
    for (Widget* r : result) {
      if (i > 0 && visited.contains(r)) continue;
      CollectElementsBySimpleSelector(r, &narrow_result, components[i], i == 0,
                                      &visited);
    }
    result = std::move(narrow_result);
    if (result.empty()) break;
  }

  return result;
}

std::vector<Widget*> StyleManager::GetElementsBySelector(
    Widget* pRootItem, std::string_view selector) {
  if (!pRootItem) return {};
  return GetElementsByComponents(pRootItem, SplitByWhitespace(selector));
}

void StyleManager::ApplyStyles(Widget* pRootItem) {
  if (!pRootItem) return;
  for (const auto& r : rules_) {
    std::vector<Widget*> items =
        GetElementsByComponents(pRootItem, r.selector.components);

    for (auto& item : items) {
      for (const auto& decl : r.declarations) {
        if (!item->ApplyParsedStyle(decl, r.selector.pseudo_tags)) {
          Log_Dbg("[css] rule {:s} was not handled by item '{:s}' #{:s} .{:s}",
                  decl.name, item->GetType(), item->GetID(),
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

  const std::vector<std::string> empty_pseudo;
  for (const auto& decl : dRuleset) {
    if (!pRootItem->ApplyParsedStyle(decl, empty_pseudo)) {
      Log_Dbg("[css] rule '{:s}' was not handled by item '{:s}' #{:s} .{:s}",
              decl.name, pRootItem->GetType(), pRootItem->GetID(),
              pRootItem->GetClassString());
    }
  }
}

}  // namespace gui
