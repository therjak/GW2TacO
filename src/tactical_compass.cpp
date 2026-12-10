module;
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "src/base/color.h"

module taco.tactical_compass;

import math;
import taco.gw2_tactical;
import taco.language;
import taco.mumble_link;
import taco.overlay_config;
import whiteboard;
import xml;

using math::PI;
using math::Point;
using math::Rect;
using math::Vector2;
using math::Vector3;
using math::Vector4;

void GW2TacticalCompass::DrawTacticalCompass(gui::DrawAPI* api) {
  Rect draw_rect = GetClientRect();

  glm::mat4 cam = glm::lookAtLH(
      mumble_link.GetCamPosition(),
      mumble_link.GetCamPosition() + mumble_link.GetCamDir(),
      glm::vec3(0.0f, 1.0f, 0.0f));
  glm::mat4 persp = glm::perspectiveLH_ZO(
      mumble_link.GetFov(),
      draw_rect.Width() / static_cast<float>(draw_rect.Height()), 0.01f,
      1000.0f);

  const auto& acp = mumble_link.GetAveragedCharPosition();
  Vector4 char_pos = Vector4(acp.x, acp.y, acp.z, 1.0f);

  float r_world = GameToWorldCoords(40);

  Vector4 cam_space_char = char_pos;
  Vector4 cam_space_eye = char_pos + Vector4(0, 3, 0, 0);

  Vector4 screen_space_char = persp * (cam * cam_space_char);
  screen_space_char /= screen_space_char.w;
  Vector4 screen_space_eye = persp * (cam * cam_space_eye);
  screen_space_eye /= screen_space_eye.w;

  auto pos = (Vector3(acp) - mumble_link.GetCamPosition());
  pos.y = 0;
  bool zoomed_in = glm::length(pos) < 0.13;

  Vector4 cam_pos =
      Vector4(mumble_link.GetCamPosition().x, mumble_link.GetCamPosition().y,
              mumble_link.GetCamPosition().z, 1.0f);
  Vector2 cam_dir = glm::normalize(
      Vector2(cam_space_char.x - cam_pos.x, cam_space_char.z - cam_pos.z));

  gui::Font* f = GetFont(GetState());

  std::string txt[4] = {DICT("compassnorth"), DICT("compasseast"),
                        DICT("compasssouth"), DICT("compasswest")};

  for (int x = 0; x < 4; x++) {
    float a1 = 1.0f;
    float f1 = x / static_cast<float>(4) * PI * 2;
    Vector4 p1 = Vector4(r_world * sinf(f1), 1.0f, r_world * cosf(f1), 0.0f);

    if (!zoomed_in) {
      a1 = 1 - std::pow(std::max(0.f, glm::dot(cam_dir, glm::normalize(
                                                            Vector2(p1.x, p1.z)))),
                        10.0f);
    }

    p1 = p1 + char_pos;
    p1 = cam * p1;
    p1 /= p1.w;

    if (p1.z < 0.01) continue;

    p1.z = std::max(0.01f, p1.z);
    p1 = persp * p1;
    p1 /= p1.w;

    if (a1 < 1) {
      a1 = 1 -
           (1 - a1) * (1 - powf((p1.y - screen_space_char.y) /
                                    (screen_space_eye.y - screen_space_char.y),
                                10.0f));
    }

    p1 = p1 * 0.5f + Vector4(0.5f, 0.5f, 0.5f, 0.0f);

    Point pa = Point(static_cast<int>(p1.x * draw_rect.Width()),
                     static_cast<int>((1 - p1.y) * draw_rect.Height()));

    a1 = std::max(0.f, std::min(1.f, a1)) * 255.f;

    Rect cent = Rect(pa, pa);
    Point p = f->GetCenter(txt[x], cent);
    f->Write(api, txt[x], p,
             Color(228, 210, 157, static_cast<uint8_t>(a1 * GetMapFade())));
  }
}

void GW2TacticalCompass::OnDraw(gui::DrawAPI* api) {
  if (!mumble_link.IsValid()) return;

  if (GetConfigValue("TacticalCompassVisible")) DrawTacticalCompass(api);
}

GW2TacticalCompass::GW2TacticalCompass() : GuiType() {}
GW2TacticalCompass::~GW2TacticalCompass() = default;

gui::Widget* GW2TacticalCompass::Factory(gui::Widget* root, const xml::XMLNode& node,
                                         const Rect& pos) {
  return GW2TacticalCompass::Create(root, pos);
}

bool GW2TacticalCompass::IsMouseTransparent(const Point& client_space_point,
                                            gui::MessageType type) {
  return true;
}
