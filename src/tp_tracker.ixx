module;
#include <cassert>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

export module taco.tp_tracker;

import math;
import taco.api_scheduler;
import taco.web;
import whiteboard;
import xml;

export class TPTracker : public gui::GuiType<"tptracker", gui::Widget> {
 public:
  TPTracker();
  ~TPTracker() override;
  static inline TPTracker* Create(gui::Widget* parent, math::Rect position) {
    auto p = std::make_unique<TPTracker>();
    p->Initialize(parent, position);
    TPTracker* r = p.get();
    assert(parent);
    parent->AddChild(std::move(p));
    return r;
  }

  static gui::Widget* Factory(gui::Widget* root, const xml::XMLNode& node,
                              const math::Rect& pos);

  bool IsMouseTransparent(const math::Point& client_space_point,
                          gui::MessageType type) override;

 private:
  struct DownloadedIcon {
    int32_t item_id = 0;
    int32_t width = 0;
    int32_t height = 0;
    std::vector<uint8_t> pixels;
  };

  struct TPSnapshot {
    std::vector<TransactionItem> buys;
    std::vector<TransactionItem> sells;
    std::vector<GW2ItemData> new_items;
    std::vector<DownloadedIcon> new_icons;
    std::vector<CommercePrice> prices;
  };

  void OnDraw(gui::DrawAPI* api) override;

  std::string active_api_key_;
  taco::PeriodicData<TPSnapshot> tp_data_;

  std::vector<TransactionItem> buys_;
  std::vector<TransactionItem> sells_;
};
