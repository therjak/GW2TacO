module;
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <unordered_map>
#include <vector>

#include "src/base/color.h"
#include "src/util/png_decompressor.h"

module taco.tp_tracker;

import math;
import taco.api_scheduler;
import taco.gw2;
import taco.gw2_tactical;
import taco.language;
import taco.overlay_config;
import taco.web;
import time;
import whiteboard;

using math::Point;
using math::Rect;

namespace {
std::mutex item_data_cache_mtx;
std::unordered_map<int32_t, GW2ItemData> item_data_cache;

bool HasGW2ItemData(int32_t item_id) {
  std::lock_guard<std::mutex> lock_guard(item_data_cache_mtx);
  return item_data_cache.find(item_id) != item_data_cache.end();
}

GW2ItemData GetGW2ItemData(int32_t item_id) {
  std::lock_guard<std::mutex> lock_guard(item_data_cache_mtx);
  if (item_data_cache.find(item_id) != item_data_cache.end()) {
    return item_data_cache[item_id];
  }
  return {};
}

void SetGW2ItemData(GW2ItemData& data) {
  std::lock_guard<std::mutex> lock_guard(item_data_cache_mtx);
  item_data_cache[data.item_id] = data;
}

}  // namespace

extern "C++" std::string FetchHTTPS(std::string_view url, std::string_view path);

__inline std::string ToGold(int32_t value) {
  int32_t copper = value % 100;
  value /= 100;
  int32_t silver = value % 100;
  value /= 100;

  std::string result;
  if (value) {
    result = std::format("{:d}{:s} {:02d}{:s} {:02d}{:s}", value, DICT("gold"),
                         silver, DICT("silver"), copper, DICT("copper"));
  } else {
    if (silver) {
      result = std::format("{:d}{:s} {:02d}{:s}", silver, DICT("silver"),
                           copper, DICT("copper"));
    } else {
      result = std::format("{:d}{:s}", copper, DICT("copper"));
    }
  }

  return result;
}

void TPTracker::OnDraw(gui::DrawAPI* api) {
  gui::Font* f = GetFont(GetState());
  int32_t size = f->GetLineHeight();

  if (!HasConfigValue("TPTrackerOnlyShowOutbid")) {
    SetConfigValue("TPTrackerOnlyShowOutbid", 0);
  }

  if (!HasConfigValue("TPTrackerShowBuys")) {
    SetConfigValue("TPTrackerShowBuys", 1);
  }

  if (!HasConfigValue("TPTrackerShowSells")) {
    SetConfigValue("TPTrackerShowSells", 1);
  }

  if (!HasConfigValue("TPTrackerNextSellOnly")) {
    SetConfigValue("TPTrackerNextSellOnly", 0);
  }

  int32_t only_show_outbid = GetConfigValue("TPTrackerOnlyShowOutbid");
  int32_t next_sell_only = GetConfigValue("TPTrackerNextSellOnly");

  GW2::APIKeyManager::Status status =
      GW2::api_key_manager.DisplayStatusText(api, f);
  GW2::APIKey* key = GW2::api_key_manager.GetIdentifiedAPIKey();

  if (key && key->Valid()) {
    const std::string key_str = key->Key();
    if (!tp_data_.IsRunning() || active_api_key_ != key_str) {
      active_api_key_ = key_str;
      tp_data_.Start(
          taco::GetApiScheduler(), std::chrono::milliseconds(150000),
          [api_key = key_str](std::stop_token st) -> std::optional<TPSnapshot> {
            if (st.stop_requested()) return std::nullopt;
            TPSnapshot snap;

            auto qbuys =
                GW2::QueryAPI("/v2/commerce/transactions/current/buys", api_key);
            if (st.stop_requested()) return std::nullopt;
            auto qsells = GW2::QueryAPI(
                "/v2/commerce/transactions/current/sells", api_key);
            if (st.stop_requested()) return std::nullopt;

            snap.buys = ParseTransactionList(qbuys);
            snap.sells = ParseTransactionList(qsells);

            std::vector<int32_t> unknown_items;
            std::vector<int32_t> price_check_list;

            auto process_items = [&](const std::vector<TransactionItem>& items) {
              for (const auto& item_data : items) {
                if (!HasGW2ItemData(item_data.item_id) &&
                    std::find(unknown_items.begin(), unknown_items.end(),
                              item_data.item_id) == unknown_items.end()) {
                  unknown_items.push_back(item_data.item_id);
                }

                if (std::find(price_check_list.begin(), price_check_list.end(),
                              item_data.item_id) == price_check_list.end()) {
                  price_check_list.push_back(item_data.item_id);
                }
              }
            };

            process_items(snap.buys);
            process_items(snap.sells);

            if (!unknown_items.empty() && !st.stop_requested()) {
              std::string item_ids;
              for (const auto& i : unknown_items) {
                item_ids += std::to_string(i) + ',';
              }

              auto items =
                  "{\"items\":" +
                  GW2::QueryAPI("/v2/items?ids=" + item_ids, api_key) + "}";

              snap.new_items = ParseGW2Items(items);

              for (const auto& item_data : snap.new_items) {
                if (st.stop_requested()) return std::nullopt;
                if (!item_data.icon_file.empty() &&
                    item_data.icon_file.find(
                        "https://render.guildwars2.com/") == 0) {
                  auto png = FetchHTTPS("render.guildwars2.com",
                                        item_data.icon_file.substr(29));

                  std::unique_ptr<uint8_t[]> image_data = nullptr;
                  int32_t x_res = 0, y_res = 0;
                  if (DecompressPNG(reinterpret_cast<uint8_t*>(png.data()),
                                    png.size(), &image_data, &x_res, &y_res)) {
                    ARGBtoABGR(image_data.get(), x_res, y_res);
                    DownloadedIcon icon;
                    icon.item_id = item_data.item_id;
                    icon.width = x_res;
                    icon.height = y_res;
                    const size_t byte_count =
                        static_cast<size_t>(x_res) * y_res * 4;
                    icon.pixels.assign(image_data.get(),
                                       image_data.get() + byte_count);
                    snap.new_icons.push_back(std::move(icon));
                  }
                }
              }
            }

            if (!price_check_list.empty() && !st.stop_requested()) {
              std::string price_ids;
              for (const auto& i : price_check_list) {
                price_ids += std::to_string(i) + ',';
              }

              auto items =
                  "{\"items\":" +
                  GW2::QueryAPI("/v2/commerce/prices?ids=" + price_ids,
                                api_key) +
                  "}";

              snap.prices = ParseCommercePrices(items);
            }

            return snap;
          });
    }
  } else if (tp_data_.IsRunning()) {
    tp_data_.Stop();
    active_api_key_.clear();
  }

  if (auto snap = tp_data_.TakeNew()) {
    for (auto item_data : snap->new_items) {
      SetGW2ItemData(item_data);
    }
    for (const auto& icon : snap->new_icons) {
      if (!HasGW2ItemData(icon.item_id) || icon.pixels.empty()) continue;
      GW2ItemData item_data = GetGW2ItemData(icon.item_id);
      Rect area = Rect(0, 0, icon.width, icon.height);
      item_data.icon = GetApplication()->GetAtlas()->AddImage(
          const_cast<uint8_t*>(icon.pixels.data()), icon.width, icon.height,
          area);
      SetGW2ItemData(item_data);
    }
    for (const auto& price : snap->prices) {
      if (!HasGW2ItemData(price.id)) continue;
      if (price.buys.unit_price == 0 && price.sells.unit_price == 0) continue;
      GW2ItemData item_data = GetGW2ItemData(price.id);
      item_data.buy_price = price.buys.unit_price;
      item_data.sell_price = price.sells.unit_price;
      SetGW2ItemData(item_data);
    }
    buys_ = snap->buys;
    sells_ = snap->sells;
  }

  int32_t posy = 0;
  int32_t lh = f->GetLineHeight();

  if (!buys_.empty() && GetConfigValue("TPTrackerShowBuys")) {
    std::vector<int32_t> showed_already;

    int32_t text_pos_y = posy;
    int32_t written_count = 0;

    posy += lh + 2;

    for (size_t x = 0; x < buys_.size(); x++) {
      if (!HasGW2ItemData(buys_[x].item_id)) continue;

      const auto& itemData = GetGW2ItemData(buys_[x].item_id);
      bool outbid = buys_[x].price < itemData.buy_price;

      if (next_sell_only &&
          std::find(showed_already.begin(), showed_already.end(),
                    itemData.item_id) != showed_already.end()) {
        continue;
      }

      if (!only_show_outbid || outbid) {
        int32_t price = buys_[x].price;
        if (next_sell_only) {
          for (size_t y = x; y < buys_.size(); y++) {
            if (buys_[y].item_id == buys_[x].item_id) {
              price = std::max(buys_[y].price, buys_[x].price);
            }
          }
        }

        if (itemData.icon) {
          api->DrawAtlasElement(itemData.icon,
                                Rect(lh, posy, lh * 2 + 5, posy + lh + 5),
                                false, false, true, true, Color{0xffffffff});
        }
        auto text = itemData.name + " " + ToGold(price);
        if (buys_[x].quantity > 1) {
          text = std::format("{:d} ", buys_[x].quantity) + text;
        }
        f->Write(api, text, Point(static_cast<int>(lh * 2.5 + 3), posy + 3),
                 !outbid ? Color{0xffffffff} : Color{0xffee6655});
        written_count++;
        posy += lh + 6;
        if (next_sell_only) {
          if (std::find(showed_already.begin(), showed_already.end(),
                        itemData.item_id) == showed_already.end()) {
            showed_already.push_back(itemData.item_id);
          }
        }
      }
    }
    posy += 2;

    if (written_count) {
      f->Write(api, DICT(only_show_outbid ? "outbidbuys" : "buylist"),
               Point(0, text_pos_y), Color{0xffffffff});
    } else {
      posy -= lh + 4;
    }
  }

  if (!sells_.empty() && GetConfigValue("TPTrackerShowSells")) {
    std::vector<int32_t> showed_already;

    int32_t text_pos_y = posy;
    int32_t written_count = 0;

    posy += lh + 2;

    for (size_t x = 0; x < sells_.size(); x++) {
      if (!HasGW2ItemData(sells_[x].item_id)) continue;
      const auto& itemData = GetGW2ItemData(sells_[x].item_id);
      bool outbid = sells_[x].price > itemData.sell_price;

      if (next_sell_only &&
          std::find(showed_already.begin(), showed_already.end(),
                    itemData.item_id) != showed_already.end()) {
        continue;
      }

      if (!only_show_outbid || outbid) {
        int32_t price = sells_[x].price;
        if (next_sell_only) {
          for (size_t y = x; y < sells_.size(); y++) {
            if (sells_[y].item_id == sells_[x].item_id) {
              price = std::min(sells_[y].price, sells_[x].price);
            }
          }
        }

        if (itemData.icon) {
          api->DrawAtlasElement(itemData.icon,
                                Rect(lh, posy, lh * 2 + 5, posy + lh + 5),
                                false, false, true, true, Color{0xffffffff});
        }
        auto text = itemData.name + " " + ToGold(price);
        if (sells_[x].quantity > 1) {
          text = std::format("{:d} ", sells_[x].quantity) + text;
        }
        f->Write(api, text, Point(static_cast<int>(lh * 2.5 + 3), posy + 3),
                 !outbid ? Color{0xffffffff} : Color{0xffee6655});
        written_count++;
        posy += lh + 6;
        if (next_sell_only) {
          if (std::find(showed_already.begin(), showed_already.end(),
                        itemData.item_id) == showed_already.end()) {
            showed_already.push_back(itemData.item_id);
          }
        }
      }
    }

    if (written_count) {
      f->Write(api, DICT(only_show_outbid ? "outbidsells" : "selllist"),
               Point(0, text_pos_y), Color{0xffffffff});
    }
  }

  DrawBorder(api);
}

TPTracker::TPTracker() : GuiType() {}

TPTracker::~TPTracker() {}

gui::Widget* TPTracker::Factory(gui::Widget* root, const xml::XMLNode& node,
                                const Rect& pos) {
  return TPTracker::Create(root, pos);
}

bool TPTracker::IsMouseTransparent(const Point& client_space_point,
                                   gui::MessageType type) {
  return true;
}
