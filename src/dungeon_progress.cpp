module;
#include <algorithm>
#include <cctype>
#include <chrono>
#include <format>
#include <optional>
#include <stop_token>
#include <string>
#include <unordered_map>

#include "src/base/color.h"

module taco.dungeon_progress;

import math;
import taco.api_scheduler;
import taco.gw2;
import taco.gw2_tactical;
import taco.language;
import taco.overlay_config;
import time;
import whiteboard;
import xml;

using math::Point;
using math::Rect;

void DungeonProgress::OnDraw(gui::DrawAPI* api) {
  gui::Font* f = GetFont(GetState());

  GW2::APIKeyManager::Status status =
      GW2::api_key_manager.DisplayStatusText(api, f);
  if (status != GW2::APIKeyManager::Status::OK) {
    if (dungeon_data_.IsRunning()) {
      dungeon_data_.Stop();
      active_api_key_.clear();
    }
    return;
  }
  GW2::APIKey* key = GW2::api_key_manager.GetIdentifiedAPIKey();

  if (key && key->Valid()) {
    const std::string key_str = key->Key();
    if (!dungeon_data_.IsRunning() || active_api_key_ != key_str) {
      active_api_key_ = key_str;
      dungeon_data_.Start(
          taco::GetApiScheduler(), std::chrono::milliseconds(150000),
          [api_key = key_str](std::stop_token st) -> std::optional<DungeonSnapshot> {
            if (st.stop_requested()) return std::nullopt;
            DungeonSnapshot snap;
            snap.dungeons = GW2::QuerySet("/v2/account/dungeons", api_key);
            if (st.stop_requested()) return std::nullopt;
            snap.frequenter = GW2::QueryAchievementBits(2963, api_key);
            return snap;
          });
    }
  } else if (dungeon_data_.IsRunning()) {
    dungeon_data_.Stop();
    active_api_key_.clear();
  }

  if (auto snap = dungeon_data_.TakeNew()) {
    for (auto& d : dungeons_) {
      for (auto& p : d.paths_) {
        p.finished_ = snap->dungeons.contains(std::string(p.name_));
        if (p.id_ >= 0) {
          p.frequenter_ = snap->frequenter.contains(p.id_);
        }
      }
    }
  }

  int32_t posy = 1;
  int32_t textwidth = 0;

  for (const auto& d : dungeons_) {
    textwidth = std::max(textwidth, f->GetWidth(d.short_name_, false));
  }

  for (auto& d : dungeons_) {
    f->Write(api, (std::string(d.short_name_) + ":"), Point(0, posy + 1),
             Color{0xffffffff});
    int32_t posx = textwidth + f->GetLineHeight() / 2;
    for (int y = 0; y < d.paths_.size(); y++) {
      auto& p = d.paths_[y];

      Rect r = Rect(posx, posy, posx + f->GetLineHeight() * 2,
                    posy + f->GetLineHeight() - 1);
      Rect cr = api->GetCropRect();
      api->SetCropRect(ClientToScreen(r));
      posx += f->GetLineHeight() * 2 + 1;
      if (y == 0) {
        posx += f->GetLineHeight() / 2;
      }
      { api->DrawRect(r, p.finished_ ? Color{0x8033cc11} : Color{0x80cc3322}); }
      std::string s = y == 0 ? "S" : std::format("P{:d}", y);

      if (d.short_name_ == "TA") {
        switch (y) {
          case 1:
            s = "Up";
            break;
          case 2:
            s = "Fwd";
            break;
          case 3:
            s = "Ae";
            break;
        }
      }

      Point tp = f->GetTextPosition(
          s, r + Rect(-3, 0, 0, 0), gui::TextAlignmentX::WBTA_CENTERX,
          gui::TextAlignmentY::WBTA_TOP, gui::TextTransform::WBTT_NONE);
      tp.y = posy + 1;
      f->Write(api, s, tp, Color{0xffffffff});
      {
        api->DrawRectBorder(
            r, p.frequenter_ ? Color{0xffffcc00} : Color{0x80000000});
      }
      api->SetCropRect(cr);
    }
    posy += f->GetLineHeight();
  }

  DrawBorder(api);
}

namespace {
constexpr auto st = "Story";
constexpr auto ex = "Explorable";
constexpr int32_t ignore = -1;  // does not count for dungeon frequenter
}  // namespace

DungeonProgress::DungeonProgress()
    : GuiType(),
      dungeons_{
          Dungeon{"ascalonian_catacombs",
                  "AC",
                  {{"ac_story", st, 4},
                   {"hodgins", ex, 5},
                   {"detha", ex, 6},
                   {"tzark", ex, 7}}},
          Dungeon{"caudecus_manor",
                  "CM",
                  {{"cm_story", st, 12},
                   {"asura", ex, 13},
                   {"seraph", ex, 14},
                   {"butler", ex, 15}}},
          Dungeon{"twilight_arbor",
                  "TA",
                  {{"ta_story", st, 20},
                   {"leurent", ex, 21},
                   {"vevina", ex, 22},
                   {"aetherpath", ex, 23}}},
          Dungeon{"sorrows_embrace",
                  "SE",
                  {{"se_story", st, 16},
                   {"fergg", ex, 17},
                   {"rasalov", ex, 18},
                   {"koptev", ex, 19}}},
          Dungeon{"citadel_of_flame",
                  "CoF",
                  {{"cof_story", st, 28},
                   {"ferrah", ex, 29},
                   {"magg", ex, 30},
                   {"rhiannon", ex, 31}}},
          Dungeon{"honor_of_the_waves",
                  "HotW",
                  {{"hotw_story", st, 24},
                   {"butcher", ex, 25},
                   {"plunderer", ex, 26},
                   {"zealot", ex, 27}}},
          Dungeon{"crucible_of_eternity",
                  "CoE",
                  {{"coe_story", st, 0},
                   {"submarine", ex, 1},
                   {"teleporter", ex, 2},
                   {"front_door", ex, 3}}},
          Dungeon{"ruined_city_of_arah",
                  "Arah",
                  {{"arah_story", st, ignore},
                   {"jotun", ex, 8},
                   {"mursaat", ex, 9},
                   {"forgotten", ex, 10},
                   {"seer", ex, 11}}},
      } {}

DungeonProgress::~DungeonProgress() {}

gui::Widget* DungeonProgress::Factory(gui::Widget* root, const xml::XMLNode& node,
                                      const Rect& pos) {
  return DungeonProgress::Create(root, pos);
}

bool DungeonProgress::IsMouseTransparent(const Point& client_space_point,
                                         gui::MessageType type) {
  return true;
}
