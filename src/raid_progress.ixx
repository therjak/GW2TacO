module;
#include <atomic>
#include <cassert>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

export module taco.raid_progress;

import math;
import taco.api_scheduler;
import whiteboard;
import xml;

export struct RaidEvent {
  enum class Type : char { Boss, Checkpoint };
  RaidEvent(std::string_view name, Type type)
      : name(name), type(std::move(type)) {}
  RaidEvent(const RaidEvent& e) : name(e.name), type(e.type) {}
  std::string_view name;
  Type type;
  std::atomic<bool> finished = false;
};

export struct Wing {
  std::string_view name;
  std::vector<RaidEvent> events;
};

export struct Raid {
  std::string_view name;
  std::string_view short_name;
  std::string_view config_name;
  std::vector<Wing> wings;
};

export class RaidProgress : public gui::GuiType<"raidprogress", gui::Widget> {
 public:
  RaidProgress();
  ~RaidProgress() override;
  static inline RaidProgress* Create(gui::Widget* parent, math::Rect position) {
    auto p = std::make_unique<RaidProgress>();
    p->Initialize(parent, position);
    RaidProgress* r = p.get();
    assert(parent);
    parent->AddChild(std::move(p));
    return r;
  }

  static gui::Widget* Factory(gui::Widget* root, const xml::XMLNode& node,
                              const math::Rect& pos);

  bool IsMouseTransparent(const math::Point& client_space_point,
                          gui::MessageType type) override;
  std::vector<Raid>& GetRaids();

 private:
  void OnDraw(gui::DrawAPI* api) override;

  math::Point last_pos_;
  std::string active_api_key_;
  taco::PeriodicData<std::unordered_set<std::string>> raid_data_;
  std::vector<Raid> raids_;
};
