module;
#include <cassert>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/base/color.h"

export module taco.map_timer;

import math;
import taco.api_scheduler;
import whiteboard;
import xml;

export class GW2MapTimer : public gui::GuiType<"maptimer", gui::Widget> {
 public:
  struct Event {
    std::string name;
    std::string waypoint;
    std::string world_boss_id;
    int length = 0;
    int start = 0;
    Color color;
  };

  struct Map {
    std::string name;
    std::string chest_id;
    std::string category;
    int length = 0;
    int start = 0;
    std::string id;
    bool display = true;
    std::vector<Event> events;
  };

  struct Category {
    std::string id;
    std::string name;
    Color color;
  };

 public:
  GW2MapTimer();
  ~GW2MapTimer() override;
  static inline GW2MapTimer* Create(gui::Widget* parent, math::Rect position) {
    auto p = std::make_unique<GW2MapTimer>();
    p->Initialize(parent, position);
    GW2MapTimer* r = p.get();
    assert(parent);
    parent->AddChild(std::move(p));
    return r;
  }

  static gui::Widget* Factory(gui::Widget* root, const xml::XMLNode& node,
                              const math::Rect& pos);

  std::vector<Map> maps_;
  std::unordered_map<std::string, Category> categories_;

 private:
  bool IsScrollbarVisible();
  void OnResize(const math::Size& s) override;
  int32_t GetScrollbarStep() override;
  Widget* GetItemUnderMouse(const math::Point& point,
                            const math::Rect& crop_rect,
                            gui::MessageType type) override;
  void CollectInputRects(const math::Rect& crop_rect,
                         std::vector<math::Rect>& out_rects,
                         bool include_self = true) override;
  void OnDraw(gui::DrawAPI* api) override;
  void SetLayout(const xml::XMLNode& node);
  void UpdateScrollbarData(int ypos, const math::Rect& cl);

  struct MapTimerSnapshot {
    std::unordered_set<std::string> world_bosses;
    std::unordered_set<std::string> mapchests;
  };

  int32_t last_ypos_ = -1;

  std::string active_api_key_;
  taco::PeriodicData<MapTimerSnapshot> map_timer_data_;

  std::unordered_set<std::string> world_bosses_;
  std::unordered_set<std::string> mapchests_;
};
