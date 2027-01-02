module;

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

export module whiteboard:layout_builder;

import :gui_item;
import math;
import string_hash;
import xml;

export namespace gui {

using FactoryCallback = Widget*(__cdecl*)(Widget* root,
                                          const xml::XMLNode& node,
                                          const math::Rect& pos);

}  // namespace gui

namespace gui {

class LayoutBuilder {
 public:
  LayoutBuilder() = default;

  void RegisterDefaultFactories();
  void RegisterFactoryCallback(std::string_view element_name,
                               FactoryCallback callback);

  bool LoadXMLLayout(std::string_view xml_data);
  bool LoadXMLLayoutFromFile(std::string_view file_name);

  bool GenerateGUI(Widget* root, std::string_view layout) const;
  bool GenerateGUITemplate(Widget* root, std::string_view layout,
                           std::string_view template_id) const;

  void Clear();

 private:
  bool GenerateGUIFromXML(Widget* root, xml::XMLDocument* doc) const;
  bool GenerateGUITemplateFromXML(Widget* root, xml::XMLDocument* doc,
                                  std::string_view template_id) const;
  bool ProcessGUIXML(Widget* root, const xml::XMLNode& node) const;
  bool GenerateGUIFromXMLNode(Widget* root, const xml::XMLNode& node,
                              math::Rect& pos) const;
  Widget* GenerateUIItem(Widget* root, const xml::XMLNode& node,
                         const math::Rect& pos) const;

  std::unordered_map<std::string, std::unique_ptr<xml::XMLDocument>,
                     base::TransparentStringHash, std::equal_to<>>
      layout_repository_;
  std::unordered_map<std::string, FactoryCallback, base::TransparentStringHash,
                     std::equal_to<>>
      factory_callbacks_;
};

}  // namespace gui
