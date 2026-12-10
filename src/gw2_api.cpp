module;
#include <algorithm>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/base/color.h"
#include "src/base/logger.h"

module taco.gw2;

import math;
import taco.api_scheduler;
import taco.language;
import taco.mumble_link;
import taco.overlay_config;
import taco.web;
import whiteboard;

using math::Point;

extern "C++" std::string FetchHTTPS(std::string_view url, std::string_view path);

std::string FetchAPIData(std::string_view path, std::string_view apiKey) {
  bool hasquestionmark = false;

  if (std::find(path.begin(), path.end(), '?') != path.end()) {
    hasquestionmark = true;
  }

  std::string ask(path);
  if (hasquestionmark) {
    ask += "&access_token=";
  } else {
    ask += "?access_token=";
  }
  ask += apiKey;

  return FetchHTTPS("api.guildwars2.com", ask);
}

namespace GW2 {

std::string QueryAPI(std::string_view path, std::string_view api_key) {
  Log_Nfo("[GW2TacO] Querying the API: {:s}", path);
  return FetchAPIData(path, api_key);
}

std::unordered_set<std::string> QuerySet(std::string_view path,
                                         std::string_view api_key) {
  const auto q = QueryAPI(path, api_key);
  return ParseArray(q);
}

std::unordered_set<int32_t> QueryAchievementBits(int id,
                                                 std::string_view api_key) {
  const auto q =
      QueryAPI("/v2/account/achievements?ids=" + std::to_string(id), api_key);
  std::unordered_set<int32_t> ret;
  auto achievement = ParseAccountAchievement(q);
  for (int32_t bit : achievement.bits) {
    ret.emplace(bit);
  }
  return ret;
}

APIKey::APIKey(std::string_view key) : api_key_(key) {}

APIKey::~APIKey() {}

void APIKey::FetchData() {
  if (fetch_state_ && fetch_state_->in_flight.load()) {
    return;
  }

  auto state = std::make_shared<FetchState>();
  state->in_flight.store(true);
  fetch_state_ = state;
  std::string api_key_copy = api_key_;

  auto id = taco::GetApiScheduler().PostOnce(
      [state = std::move(state),
       api_key = std::move(api_key_copy)](std::stop_token st) {
        struct InFlightGuard {
          std::atomic<bool>& flag;
          ~InFlightGuard() { flag.store(false); }
        } guard{state->in_flight};

        if (st.stop_requested()) return;

        KeyData new_key_data;

        auto keyData = GW2::QueryAPI("/v2/tokeninfo", api_key);
        if (st.stop_requested()) return;

        auto token_info = ParseTokenInfo(keyData);

        if (token_info.name.has_value()) {
          new_key_data.key_name = token_info.name.value();
        } else {
          new_key_data.valid = false;
        }

        if (token_info.permissions.has_value()) {
          for (const auto& cap : token_info.permissions.value()) {
            new_key_data.caps.insert(cap);
          }
        } else {
          new_key_data.valid = false;
        }

        if (new_key_data.caps.contains("account") && !st.stop_requested()) {
          auto accountData = GW2::QueryAPI("/v2/account", api_key);
          if (st.stop_requested()) return;
          auto account_info = ParseAccountInfo(accountData);

          if (account_info.name.has_value()) {
            new_key_data.account_name = account_info.name.value();
          }

          if (account_info.world.has_value()) {
            new_key_data.world_id = account_info.world.value();
          }
        }
        if (st.stop_requested()) return;

        if (new_key_data.caps.contains("characters")) {
          auto characterData = GW2::QueryAPI("/v2/characters", api_key);
          if (st.stop_requested()) return;
          auto characters = ParseArray(characterData);
          if (characters.empty()) {
            Log_Err(
                "[GW2TacO] Unexpected result from API characters endpoint: "
                "{:s}",
                characterData);
            Log_Err(
                "[GW2TacO] CHARACTERS WON'T BE RECOGNIZED FOR API KEY NAMED "
                "{:s}",
                new_key_data.key_name);
          } else {
            new_key_data.char_names = characters;
          }
        } else {
          Log_Err(
              "[GW2TacO] API error: API key '{:s} - {:s} ({:s})' doesn't have "
              "the 'characters' permission - account identification through "
              "Mumble Link will not be possible.",
              new_key_data.account_name, new_key_data.key_name, api_key);
        }
        if (st.stop_requested()) return;

        state->queue.push(new_key_data);
        state->initialized.store(true);
      });
  if (id == 0) {
    fetch_state_->in_flight.store(false);
  }
  fetch_task_ = taco::ScopedTask(&taco::GetApiScheduler(), id);
}

bool APIKey::HasCaps(std::string_view cap) {
  return key_data.caps.contains(std::string(cap));
}

std::string APIKey::QueryAPI(std::string_view path) const {
  return GW2::QueryAPI(path, api_key_);
}

void APIKey::SetKey(std::string_view key) {
  fetch_task_.Reset();
  api_key_ = key;
  fetch_state_.reset();
  FetchData();
}

bool APIKey::Valid() {
  if (!fetch_state_->initialized.load()) {
    return false;
  }
  const auto& new_data = fetch_state_->queue.pop();
  if (new_data.has_value()) {
    auto data = new_data.value();
    std::swap(key_data, data);
  }
  return key_data.valid;
}

std::unordered_set<std::string> APIKey::QuerySet(std::string_view path) const {
  return GW2::QuerySet(path, api_key_);
}

std::unordered_set<int32_t> APIKey::QueryAchievementBits(int id) const {
  return GW2::QueryAchievementBits(id, api_key_);
}

APIKey* APIKeyManager::GetIdentifiedAPIKey() {
  std::scoped_lock l(key_mutex_);
  if (!mumble_link.IsValid()) {
    return nullptr;
  }
  if (mumble_link.char_name.empty()) {
    return nullptr;
  }
  if (keys_.empty()) {
    return nullptr;
  }

  if (!initialized_) {
    Initialize();
  }

  for (auto& key : keys_) {
    if (!key->Valid()) {
      continue;
    }

    auto& cn = key->key_data.char_names;
    if (std::find(cn.begin(), cn.end(), mumble_link.char_name) != cn.end()) {
      return key.get();
    }
  }

  return nullptr;
}

APIKeyManager::Status APIKeyManager::GetStatus() {
  if (!initialized_) {
    Initialize();
  }

  {
    std::scoped_lock l(key_mutex_);
    if (keys_.empty()) {
      return Status::KeyNotSet;
    }
  }

  APIKey* key = GetIdentifiedAPIKey();
  if (!key) {
    std::scoped_lock l(key_mutex_);
    for (const auto& key : keys_) {
      if (!key->fetch_state_->initialized.load()) {
        return Status::Loading;
      }
    }
    if (mumble_link.char_name.empty()) {
      return Status::WaitingForMumbleCharacterName;
    }
    return Status::CouldNotIdentifyAccount;
  }

  if (!key->fetch_state_->initialized.load()) {
    return Status::Loading;
  }

  return Status::OK;
}

APIKeyManager::Status APIKeyManager::DisplayStatusText(gui::DrawAPI* API,
                                                       gui::Font* font) {
  APIKeyManager::Status status = GetStatus();

  switch (status) {
    case Status::Loading:
      font->Write(API, DICT("waitingforapi"), Point(0, 0));
      break;
    case Status::KeyNotSet:
      font->Write(API, DICT("apikeynotset1"), Point(0, 0),
                  Color(0xff, 0x40, 0x40, 0xff));
      font->Write(API, DICT("apikeynotset2"), Point(0, font->GetLineHeight()),
                  Color(0xff, 0x40, 0x40, 0xff));
      break;
    case Status::CouldNotIdentifyAccount:
      font->Write(API, DICT("couldntidentifyaccount1"), Point(0, 0),
                  Color(0xff, 0x40, 0x40, 0xff));
      font->Write(API, DICT("couldntidentifyaccount2"),
                  Point(0, font->GetLineHeight()),
                  Color(0xff, 0x40, 0x40, 0xff));
      break;
    case Status::WaitingForMumbleCharacterName:
      font->Write(API, DICT("waitingforcharactername1"), Point(0, 0));
      break;
    case Status::AllKeysInvalid:
      font->Write(API, DICT("apierror1"), Point(0, 0),
                  Color(0xff, 0x40, 0x40, 0xff));
      font->Write(API, DICT("apierror2"), Point(0, font->GetLineHeight()),
                  Color(0xff, 0x40, 0x40, 0xff));
      break;
  }
  return status;
}

void APIKeyManager::Initialize() {
  if (initialized_) return;

  if (HasConfigString("GW2APIKey")) {
    auto key = std::make_unique<APIKey>(GetConfigString("GW2APIKey"));
    RemoveConfigEntry("GW2APIKey");
    std::scoped_lock l(key_mutex_);
    keys_.emplace_back(std::move(key));
  }

  int x = 0;
  while (true) {
    std::string cfgName = "GW2APIKey" + std::to_string(x++);
    if (HasConfigString(cfgName)) {
      auto key = std::make_unique<APIKey>(GetConfigString(cfgName));
      std::scoped_lock l(key_mutex_);
      keys_.emplace_back(std::move(key));
    } else {
      break;
    }
  }

  RebuildConfigValues();

  std::scoped_lock l(key_mutex_);
  for (auto& key : keys_) {
    key->FetchData();
  }

  initialized_ = true;
}

bool APIKeyManager::empty() {
  std::scoped_lock l(key_mutex_);
  return keys_.empty();
}

APIKey* APIKeyManager::GetKey(int idx) {
  std::scoped_lock l(key_mutex_);
  return keys_[idx].get();
}

void APIKeyManager::RemoveKey(int idx) {
  std::scoped_lock l(key_mutex_);
  keys_.erase(keys_.begin() + idx);
}

size_t APIKeyManager::size() {
  std::scoped_lock l(key_mutex_);
  return keys_.size();
}

void APIKeyManager::AddKey(std::unique_ptr<APIKey>&& key) {
  std::scoped_lock l(key_mutex_);
  keys_.emplace_back(std::move(key));
}

void APIKeyManager::RebuildConfigValues() {
  int x = 0;
  while (true) {
    std::string cfgName = "GW2APIKey" + std::to_string(x++);
    if (HasConfigString(cfgName)) {
      RemoveConfigEntry(cfgName);
    } else {
      break;
    }
  }

  std::scoped_lock l(key_mutex_);
  for (size_t x = 0; x < keys_.size(); x++) {
    std::string cfgName = "GW2APIKey" + std::to_string(x);
    SetConfigString(cfgName, keys_[x]->api_key_);
  }

  SaveConfig();
}
}  // namespace GW2
