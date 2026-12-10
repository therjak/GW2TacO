module;

#include <cassert>
#include <memory>
#include <utility>
#include <vector>

#include "src/base/color.h"

export module taco.hp_grid;

import math;
import whiteboard;
import xml;

export class GW2HPGrid : public gui::GuiType<"hpgrid", gui::Widget> {
 public:
  GW2HPGrid();
  static inline GW2HPGrid* Create(gui::Widget* parent, math::Rect position) {
    auto p = std::make_unique<GW2HPGrid>();
    p->Initialize(parent, position);
    GW2HPGrid* r = p.get();
    assert(parent);
    parent->AddChild(std::move(p));
    return r;
  }
  ~GW2HPGrid() override;

  static gui::Widget* Factory(gui::Widget* root, const xml::XMLNode& node,
                              const math::Rect& pos);

  bool IsMouseTransparent(const math::Point& client_space_point,
                          gui::MessageType type) override;

  virtual void LoadGrids();

 private:
  void OnDraw(gui::DrawAPI* api) override;

  math::Point last_pos_;

  struct GridLine {
    float percentage = 0;
    Color color;
  };

  struct GridData {
    int map_id = 0;
    glm::vec3 b_sphere_center = {0, 0, 0};
    float b_sphere_radius = 0;
    std::vector<GridLine> displayed_percentages;
  };

  std::vector<GridData> grids_;
};
