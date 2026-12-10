module;
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

module taco.marker_editor;

import math;
import taco.gw2_tactical;
import taco.mumble_link;
import taco.overlay_config;
import taco.trail_logger;
import whiteboard;
import xml;

using math::Point;
using math::Rect;
using math::Vector3;

bool GW2MarkerEditor::IsMouseTransparent(const Point& client_space_point,
                                         gui::MessageType type) {
  return true;
}

GW2MarkerEditor::GW2MarkerEditor() : GuiType() {}

bool GW2MarkerEditor::Initialize(gui::Widget* parent,
                                 const math::Rect& position) {
  Widget::Initialize(parent, position);
  GetApplication()->GenerateGUITemplate(this, "gw2pois", "markereditor");
  return true;
}

GW2MarkerEditor::~GW2MarkerEditor() = default;

gui::Widget* GW2MarkerEditor::Factory(gui::Widget* root, const xml::XMLNode& node,
                                      const Rect& pos) {
  return GW2MarkerEditor::Create(root, pos);
}

void GW2MarkerEditor::OnDraw(gui::DrawAPI* api) {
  bool auto_hide = GetConfigValue("AutoHideMarkerEditor");

  if (!GetConfigValue("TacticalLayerVisible")) return;

  if (!mumble_link.IsValid()) return;

  if (mumble_link.GetMapID() == -1) return;

  const auto& m_pois = GetMapPOIs();
  for (auto& poi : m_pois) {
    const auto& cpoi = poi.second;

    if (cpoi.map_id != mumble_link.GetMapID()) continue;
    if (cpoi.External) continue;

    Vector3 v = cpoi.position - Vector3(mumble_link.GetCharPosition());
    if (glm::length(v) < cpoi.type_data_.trigger_range_) {
      if (auto_hide) {
        if (hidden_) {
          for (uint32_t z = 0; z < NumChildren(); z++) GetChild(z)->Hide(false);
        }
        hidden_ = false;
      }

      if (std::memcmp(&current_poi_, &cpoi.guid, sizeof(current_poi_)) != 0) {
        auto* type =
            dynamic_cast<gui::Label*>(FindChildByID("markertype", "label"));
        if (type) {
          std::string type_name;
          if (cpoi.category) type_name = cpoi.category->GetFullTypeName();

          type->SetText("Type: " + type_name);
          if (type_name.empty()) type->SetText("Type: undefined");
        }
      }

      current_poi_ = cpoi.guid;
      return;
    }
  }

  if (auto_hide) {
    if (!hidden_) {
      for (uint32_t x = 0; x < NumChildren(); x++) GetChild(x)->Hide(true);
    }

    hidden_ = true;
  } else {
    if (hidden_) {
      for (uint32_t x = 0; x < NumChildren(); x++) GetChild(x)->Hide(false);
    }

    hidden_ = false;
  }
}

bool GW2MarkerEditor::MessageProc(const gui::Message& message) {
  switch (message.Get()) {
    case gui::WBM_COMMAND: {
      if (hidden_) break;

      auto* b = dynamic_cast<gui::Button*>(
          GetApplication()->FindItemByGuid(message.GetTarget(), "button"));
      if (!b) break;
      if (b->GetID() == "changemarkertype") {
        auto ctx = b->OpenContextMenu(GetMousePos());
        OpenTypeContextMenu(ctx, category_list_, false, 0, true);
        change_default_ = false;
      }

      if (b->GetID() == "changedefaultmarkertype") {
        auto ctx = b->OpenContextMenu(GetMousePos());
        OpenTypeContextMenu(ctx, category_list_, false, 0, true);
        change_default_ = true;
      }

      if (b->GetID() == "starttrail") {
        b->Push(!b->IsPushed());
        b->SetText(b->IsPushed() ? "Stop Recording" : "Start New Trail");
        auto* trails = dynamic_cast<GW2TrailDisplay*>(
            GetRoot()->FindChildByID("trail", "gw2Trails"));
        if (trails) trails->StartStopTrailRecording(b->IsPushed());
      }

      if (b->GetID() == "pausetrail") {
        auto* trails = dynamic_cast<GW2TrailDisplay*>(
            GetRoot()->FindChildByID("trail", "gw2Trails"));
        if (trails) trails->PauseTrail(!b->IsPushed());
      }

      if (b->GetID() == "startnewsection") {
        auto* trails = dynamic_cast<GW2TrailDisplay*>(
            GetRoot()->FindChildByID("trail", "gw2Trails"));
        if (trails) trails->PauseTrail(false, true);
      }

      if (b->GetID() == "deletelastsegment") {
        auto* trails = dynamic_cast<GW2TrailDisplay*>(
            GetRoot()->FindChildByID("trail", "gw2Trails"));
        if (trails) trails->DeleteLastTrailSegment();
      }

      if (b->GetID() == "savetrail") {
        auto* trails = dynamic_cast<GW2TrailDisplay*>(
            GetRoot()->FindChildByID("trail", "gw2Trails"));
        if (trails) trails->ExportTrail();
      }

      if (b->GetID() == "loadtrail") {
        auto* trails = dynamic_cast<GW2TrailDisplay*>(
            GetRoot()->FindChildByID("trail", "gw2Trails"));
        if (trails) trails->ImportTrail();
      }
    } break;

    case gui::WBM_CONTEXTMESSAGE:
      if (message.Data() >= 0 && message.Data() < category_list_.size()) {
        if (!change_default_) {
          auto& m_pois = GetMapPOIs();
          m_pois[current_poi_].SetCategory(category_list_[message.Data()]);
          ExportPOIS();
          auto* type =
              dynamic_cast<gui::Label*>(FindChildByID("markertype", "label"));
          if (type) {
            type->SetText("Marker Type: " +
                          category_list_[message.Data()]->GetFullTypeName());
          }
        } else {
          default_marker_category =
              category_list_[message.Data()]->GetFullTypeName();
          auto* type = dynamic_cast<gui::Label*>(
              FindChildByID("defaultmarkertype", "label"));
          if (type) {
            type->SetText("Default Marker Type: " +
                          category_list_[message.Data()]->GetFullTypeName());
          }
        }
      }

      break;

    default:
      break;
  }

  return gui::Widget::MessageProc(message);
}
