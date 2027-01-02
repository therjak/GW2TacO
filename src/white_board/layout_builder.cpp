module;

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "src/base/logger.h"
#include "src/base/string_format.h"

module whiteboard;

import :box;
import :button;
import :gui_item;
import :label;
import :layout_builder;
import :text_box;
import :window;
import file_io;
import math;
import xml;

using math::Point;
using math::Rect;

namespace gui {

namespace {

bool ParseInt32List(std::string_view sv, std::span<int32_t> out) {
  size_t start = 0;
  for (size_t i = 0; i < out.size(); ++i) {
    const size_t comma = sv.find(',', start);
    if (i + 1 < out.size()) {
      if (comma == std::string_view::npos) return false;
    } else if (comma != std::string_view::npos) {
      return false;
    }
    const std::string_view part =
        Trim(comma == std::string_view::npos
                 ? sv.substr(start)
                 : sv.substr(start, comma - start));
    if (part.empty()) return false;
    const char* p = part.data();
    const char* const end = part.data() + part.size();
    if (*p == '+') {
      if (p + 1 >= end || !std::isdigit(static_cast<unsigned char>(p[1]))) {
        return false;
      }
      ++p;
    }
    int32_t val = 0;
    const auto [ptr, ec] = std::from_chars(p, end, val);
    if (ec != std::errc{} || ptr != end) return false;
    out[i] = val;
    if (comma != std::string_view::npos) start = comma + 1;
  }
  return true;
}

}  // namespace

void LayoutBuilder::RegisterDefaultFactories() {
  RegisterFactoryCallback("window", Window::Factory);
  RegisterFactoryCallback("button", Button::Factory);
  RegisterFactoryCallback("box", Box::Factory);
  RegisterFactoryCallback("label", Label::Factory);
  RegisterFactoryCallback("textbox", TextBox::Factory);
}

void LayoutBuilder::RegisterFactoryCallback(std::string_view element_name,
                                            FactoryCallback callback) {
  if (!callback) {
    if (auto it = factory_callbacks_.find(element_name);
        it != factory_callbacks_.end()) {
      factory_callbacks_.erase(it);
    }
    return;
  }
  if (auto it = factory_callbacks_.find(element_name);
      it != factory_callbacks_.end()) {
    it->second = callback;
    return;
  }
  factory_callbacks_.emplace(std::string(element_name), callback);
}

bool LayoutBuilder::LoadXMLLayout(std::string_view xml_data) {
  auto doc = std::make_unique<xml::XMLDocument>();
  if (!doc->LoadFromString(xml_data)) {
    Log_Err("[gui] Error loading XML Layout: parsing failed");
    return false;
  }

  xml::XMLNode root = doc->GetDocumentNode();
  if (!root.GetChildCount("guidescriptor")) {
    Log_Err("[gui] Error loading XML Layout: 'guidescriptor' member missing");
    return false;
  }

  root = root.GetChild("guidescriptor");
  if (!root.GetChildCount("gui")) {
    Log_Err("[gui] Error loading XML Layout: 'gui' member missing");
    return false;
  }

  xml::XMLNode gui_node = root.GetChild("gui");
  if (!gui_node.HasAttribute("id")) {
    Log_Err("[gui] Error loading XML Layout: 'id' member missing from 'gui'");
    return false;
  }

  const auto id = gui_node.GetAttribute("id");
  layout_repository_[id] = std::move(doc);
  return true;
}

bool LayoutBuilder::LoadXMLLayoutFromFile(std::string_view file_name) {
  auto content = base::ReadFileString(file_name);
  if (!content) {
    Log_Err("[gui] Error loading XML Layout: file '{:s}' not found", file_name);
    return false;
  }

  return LoadXMLLayout(*content);
}

bool LayoutBuilder::GenerateGUI(Widget* root, std::string_view layout) const {
  if (!root) return false;
  auto it = layout_repository_.find(layout);
  if (it == layout_repository_.end()) {
    Log_Err("[gui] Error generating UI: layout '{:s}' not loaded", layout);
    return false;
  }

  return GenerateGUIFromXML(root, it->second.get());
}

bool LayoutBuilder::GenerateGUITemplate(Widget* root, std::string_view layout,
                                        std::string_view template_id) const {
  if (!root) return false;
  auto it = layout_repository_.find(layout);
  if (it == layout_repository_.end()) {
    Log_Err("[gui] Error generating UI template: layout '{:s}' not loaded",
            layout);
    return false;
  }

  return GenerateGUITemplateFromXML(root, it->second.get(), template_id);
}

void LayoutBuilder::Clear() { layout_repository_.clear(); }

bool LayoutBuilder::GenerateGUIFromXML(Widget* root,
                                       xml::XMLDocument* doc) const {
  xml::XMLNode doc_root = doc->GetDocumentNode();
  if (!doc_root.GetChildCount("guidescriptor")) return false;

  doc_root = doc_root.GetChild("guidescriptor");
  if (!doc_root.GetChildCount("gui")) return false;

  xml::XMLNode gui_node = doc_root.GetChild("gui");
  return ProcessGUIXML(root, gui_node);
}

bool LayoutBuilder::GenerateGUITemplateFromXML(
    Widget* root, xml::XMLDocument* doc, std::string_view template_id) const {
  xml::XMLNode doc_root = doc->GetDocumentNode();
  if (!doc_root.GetChildCount("guidescriptor")) return false;

  doc_root = doc_root.GetChild("guidescriptor");

  for (int32_t x = 0; x < doc_root.GetChildCount("guitemplate"); x++) {
    xml::XMLNode t = doc_root.GetChild("guitemplate", x);
    if (t.HasAttribute("id") && t.GetAttributeAsString("id") == template_id) {
      if (t.HasAttribute("class")) {
        auto classes = Split(t.GetAttribute("class"), " ");
        for (const auto& s : classes) {
          if (!s.empty()) root->AddClass(s);
        }
      }
      return ProcessGUIXML(root, t);
    }
  }

  return false;
}

bool LayoutBuilder::ProcessGUIXML(Widget* root,
                                  const xml::XMLNode& node) const {
  Rect pos(5, 5, 25, 25);

  bool ok = true;
  for (int i = 0; i < node.GetChildCount(); i++) {
    ok &= GenerateGUIFromXMLNode(root, node.GetChild(i), pos);
    pos = Rect(pos.BottomLeft() + Point(0, 2), pos.BottomLeft() + Point(20, 22));
  }
  return ok;
}

bool LayoutBuilder::GenerateGUIFromXMLNode(Widget* root,
                                           const xml::XMLNode& node,
                                           Rect& pos) const {
  Rect item_pos = pos;

  if (node.HasAttribute("pos")) {
    const auto& pos_attr = node.GetAttribute("pos");
    std::array<int32_t, 4> rect_vals{};
    std::array<int32_t, 2> pt_vals{};
    if (ParseInt32List(pos_attr, rect_vals)) {
      item_pos.x1 = rect_vals[0];
      item_pos.y1 = rect_vals[1];
      item_pos.x2 = rect_vals[2];
      item_pos.y2 = rect_vals[3];
    } else if (ParseInt32List(pos_attr, pt_vals)) {
      item_pos.MoveTo(pt_vals[0], pt_vals[1]);
    }
  }

  if (node.HasAttribute("size")) {
    std::array<int32_t, 2> size_vals{};
    if (ParseInt32List(node.GetAttribute("size"), size_vals)) {
      item_pos.SetSize(size_vals[0], size_vals[1]);
    }
  }

  Widget* new_item = GenerateUIItem(root, node, item_pos);
  if (!new_item) return false;
  pos = item_pos;

  if (node.HasAttribute("id")) new_item->SetID(node.GetAttribute("id"));

  if (node.HasAttribute("class")) {
    auto classes = Split(node.GetAttribute("class"), " ");
    for (const auto& s : classes) {
      if (!s.empty()) new_item->AddClass(s);
    }
  }

  return ProcessGUIXML(new_item, node);
}

Widget* LayoutBuilder::GenerateUIItem(Widget* root, const xml::XMLNode& node,
                                      const Rect& pos) const {
  const std::string tag_name = node.GetNodeName();
  const auto it = factory_callbacks_.find(tag_name);
  if (it != factory_callbacks_.end() && it->second) {
    return it->second(root, node, pos);
  }

  Log_Err("[xml2gui] Unknown tag: '{:s}'", tag_name);
  return nullptr;
}

}  // namespace gui
