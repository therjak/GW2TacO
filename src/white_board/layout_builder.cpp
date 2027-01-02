module;

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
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
    if (std::count(pos_attr.begin(), pos_attr.end(), ',') == 3) {
      int32_t x1 = 0, y1 = 0, x2 = 0, y2 = 0;
      if (std::sscanf(pos_attr.c_str(), "%d,%d,%d,%d", &x1, &y1, &x2, &y2) ==
          4) {
        item_pos.x1 = x1;
        item_pos.y1 = y1;
        item_pos.x2 = x2;
        item_pos.y2 = y2;
      }
    } else {
      int32_t x = 0, y = 0;
      if (std::sscanf(pos_attr.c_str(), "%d,%d", &x, &y) == 2) {
        item_pos.MoveTo(x, y);
      }
    }
  }

  if (node.HasAttribute("size")) {
    int32_t x = 0, y = 0;
    if (std::sscanf(node.GetAttribute("size").c_str(), "%d,%d", &x, &y) == 2) {
      item_pos.SetSize(x, y);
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
