module;
#include <objbase.h>

#include <cassert>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/base/color.h"
#include "src/base/hasher.h"

export module taco.gw2_tactical;

import math;
import taco.api_scheduler;
import taco.marker_data;
import taco.poi_behavior;
import taco.tactical_category;
import taco.web;
import whiteboard;
import xml;

export using ::GUID;

export struct POI {
  void SetCategory(GW2TacticalCategory* t);

  bool IsVisible(
      const tm& ptm, const time_t& currtime,
      const std::unordered_map<int32_t, Achievement>& achievements) const;

  MarkerTypeData type_data_;
  gui::AtlasHandle icon = 0;

  math::Vector4 cameraSpacePosition;

  math::Vector3 position;
  int32_t map_id = 0;
  size_t wvw_objective_id = 0;
  std::string_view Type;

  time_t lastUpdateTime = 0;
  bool External = false;
  bool routeMember = false;

  std::string_view zip_file_;
  std::string_view icon_file_;

  GUID guid{};

  GW2TacticalCategory* category = nullptr;
};

export struct POIActivationDataKey {
  POIActivationDataKey() = default;

  POIActivationDataKey(GUID g, int inst) : guid(g), uniqueData(inst) {}

  constexpr friend bool operator==(const POIActivationDataKey& lhs,
                                   const POIActivationDataKey& rhs) = default;

  GUID guid{};
  int uniqueData = 0;
};

export namespace std {
template <>
struct hash<POIActivationDataKey> {
  std::size_t operator()(const POIActivationDataKey& guid) const;
};
}  // namespace std

export struct POIActivationData {
  GUID poiguid{};
  int uniqueData = 0;
  time_t lastUpdateTime = 0;
};

export struct POIRoute {
  std::string name;
  bool backwards = true;
  std::vector<GUID> route;
  bool external = false;
  bool hasResetPos = false;
  math::Vector3 resetPos;
  float resetRad = 0;
  int map_id = 0;

  int32_t activeItem = -1;
};

export uint32_t DictionaryHash(const GUID& i);
export uint32_t DictionaryHash(const POIActivationDataKey& i);

export struct GuidHash {
  std::size_t operator()(const GUID& guid) const;
};

export struct GuidEqual {
  bool operator()(const GUID& lhs, const GUID& rhs) const {
    return std::memcmp(&lhs, &rhs, sizeof(GUID)) == 0;
  }
};

export typedef std::unordered_map<GUID, POI, GuidHash, GuidEqual> POISet;
export extern std::unordered_map<int, POISet> POIs;

export extern std::unordered_map<POIActivationDataKey, POIActivationData>
    ActivationData;
export extern std::vector<POIRoute> Routes;
export extern gui::AtlasHandle DefaultIconHandle;

export POISet& GetMapPOIs();

export class GW2TacticalDisplay
    : public gui::GuiType<"gw2tactical", gui::Widget> {
 public:
  GW2TacticalDisplay();
  static inline GW2TacticalDisplay* Create(gui::Widget* Parent,
                                           math::Rect Position) {
    auto p = std::make_unique<GW2TacticalDisplay>();
    p->Initialize(Parent, Position);
    GW2TacticalDisplay* r = p.get();
    assert(Parent);
    Parent->AddChild(std::move(p));
    return r;
  }
  ~GW2TacticalDisplay() override;

  static gui::Widget* Factory(gui::Widget* Root, const xml::XMLNode& node,
                              const math::Rect& Pos);

  bool IsMouseTransparent(const math::Point& ClientSpacePoint,
                          gui::MessageType message_type) override;
  void RemoveUserMarkersFromMap();

 private:
  void FetchAchievements();
  void InsertPOI(POI* poi);
  void DrawPOI(gui::DrawAPI* API, const tm& ptm, const time_t& currtime,
               POI* poi, bool drawDistance, std::string* info_text);
  void DrawPOIMinimap(gui::DrawAPI* API, const math::Rect& miniRect,
                      math::Vector2 pos, const tm& ptm, const time_t& currtime,
                      const POI& poi, float alpha, float zoomLevel);
  void OnDraw(gui::DrawAPI* API) override;
  math::Vector3 ProjectTacticalPos(math::Vector3 pos, float fov, float asp);

  bool TacticalIconsOnEdge = false;
  float asp = 0;
  math::Matrix4x4 cam;
  math::Matrix4x4 persp;
  math::Rect drawrect;

  std::vector<POI*> mapPOIs;
  std::vector<POI*> minimapPOIs;
  bool drawWvWNames = false;

  std::string achievements_api_key_;
  taco::PeriodicData<std::unordered_map<int32_t, Achievement>>
      achievements_data_;
  std::unordered_map<int32_t, Achievement> achievements;
};

export void AddPOI();
export void DeletePOI();
export void UpdatePOI();
export void ImportPOIS();
export void ExportPOIS();
export void ImportPOIActivationData();

export void OpenTypeContextMenu(
    gui::ContextMenu* ctx, std::vector<GW2TacticalCategory*>& category_list_,
    bool AddVisibilityMarkers = false, int32_t BaseID = 0,
    bool closeOnClick = false);
export void OpenTypeContextMenu(
    gui::ContextItem* ctx, std::vector<GW2TacticalCategory*>& category_list_,
    bool AddVisibilityMarkers = false, int32_t BaseID = 0,
    bool closeOnClick = false);

export float WorldToGameCoords(float world);
export float GameToWorldCoords(float game);
export void FindClosestRouteMarkers(bool force);
export float GetMapFade();
export void FlushZipDict();
