module;
#include <algorithm>
#include <cstddef>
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
      const size_t rule_idx = rules_.size();
      rules_.push_back(StyleRule{std::move(parsed_selector), dRuleset});
      IndexRule(rule_idx);
    }
  }
  return true;
}

void StyleManager::IndexRule(size_t rule_idx) {
  const auto& components = rules_[rule_idx].selector.components;
  if (components.empty()) return;
  const std::string_view key = components.back();
  if (key.empty()) return;

  if (key == "*") {
    universal_rules_.push_back(rule_idx);
  } else if (key[0] == '#') {
    if (key.size() > 1) {
      id_rules_[std::string(key.substr(1))].push_back(rule_idx);
    }
  } else if (key[0] == '.') {
    if (key.size() > 1) {
      class_rules_[std::string(key.substr(1))].push_back(rule_idx);
    }
  } else {
    tag_rules_[std::string(key)].push_back(rule_idx);
  }
}

void StyleManager::Reset() {
  rules_.clear();
  id_rules_.clear();
  class_rules_.clear();
  tag_rules_.clear();
  universal_rules_.clear();
}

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

bool StyleManager::MatchesAncestors(
    const Widget* widget, const Widget* root_boundary,
    const std::vector<std::string>& components) {
  if (components.size() <= 1) return true;
  if (widget == root_boundary) return false;

  size_t comp_idx = components.size() - 2;
  const Widget* current = widget->GetParent();
  while (current) {
    if (current->IsFitForSelector(components[comp_idx])) {
      if (comp_idx == 0) return true;
      --comp_idx;
    }
    if (current == root_boundary) break;
    current = current->GetParent();
  }
  return false;
}

void StyleManager::ApplyStylesRecursive(
    Widget* widget, const Widget* root_boundary,
    std::vector<size_t>& candidates,
    std::vector<std::string_view>& type_names) const {
  if (!widget) return;

  candidates.clear();
  candidates.insert(candidates.end(), universal_rules_.begin(),
                    universal_rules_.end());

  if (const std::string_view id = widget->GetID(); !id.empty()) {
    if (auto it = id_rules_.find(id); it != id_rules_.end()) {
      candidates.insert(candidates.end(), it->second.begin(), it->second.end());
    }
  }

  for (const std::string& cls : widget->GetClasses()) {
    if (auto it = class_rules_.find(cls); it != class_rules_.end()) {
      candidates.insert(candidates.end(), it->second.begin(), it->second.end());
    }
  }

  type_names.clear();
  widget->CollectTypeNames(type_names);
  for (const std::string_view type_name : type_names) {
    if (auto it = tag_rules_.find(type_name); it != tag_rules_.end()) {
      candidates.insert(candidates.end(), it->second.begin(), it->second.end());
    }
  }

  if (candidates.size() > 1) {
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()),
                     candidates.end());
  }

  for (const size_t rule_idx : candidates) {
    const StyleRule& r = rules_[rule_idx];
    if (!MatchesAncestors(widget, root_boundary, r.selector.components)) {
      continue;
    }
    for (const auto& decl : r.declarations) {
      if (!widget->ApplyParsedStyle(decl, r.selector.pseudo_tags)) {
        Log_Dbg("[css] rule {:s} was not handled by item '{:s}' #{:s} .{:s}",
                decl.name, widget->GetType(), widget->GetID(),
                widget->GetClassString());
      }
    }
  }

  const uint32_t num_children = widget->NumChildren();
  for (uint32_t i = 0; i < num_children; ++i) {
    ApplyStylesRecursive(widget->GetChild(i), root_boundary, candidates,
                         type_names);
  }
}

void StyleManager::ApplyStyles(Widget* pRootItem) {
  if (!pRootItem || rules_.empty()) return;
  std::vector<size_t> candidates;
  std::vector<std::string_view> type_names;
  ApplyStylesRecursive(pRootItem, pRootItem, candidates, type_names);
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
