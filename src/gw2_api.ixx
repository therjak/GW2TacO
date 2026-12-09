module;
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "src/base/lock_free_queue.h"

export module taco.gw2;

import taco.api_scheduler;
import whiteboard;

export namespace GW2 {
std::string QueryAPI(std::string_view path, std::string_view api_key);
std::unordered_set<std::string> QuerySet(std::string_view path,
                                         std::string_view api_key);
std::unordered_set<int32_t> QueryAchievementBits(int id,
                                                 std::string_view api_key);

struct KeyData {
  std::unordered_set<std::string> caps;
  std::string key_name;
  std::string account_name;
  std::unordered_set<std::string> char_names;
  int world_id = 0;
  bool valid = true;
};

class APIKeyManager;

class APIKey {
 public:
  APIKey() = default;
  explicit APIKey(std::string_view key);
  virtual ~APIKey();

  void FetchData();
  bool HasCaps(std::string_view cap);
  std::string QueryAPI(std::string_view path) const;
  void SetKey(std::string_view key);
  bool Valid();
  std::string_view AccountName() const { return key_data.account_name; }
  int WorldID() const { return key_data.world_id; }

  std::unordered_set<std::string> QuerySet(std::string_view path) const;
  std::unordered_set<int32_t> QueryAchievementBits(int id) const;
  std::string Key() const { return api_key_; }

 private:
  friend class APIKeyManager;
  struct FetchState {
    std::atomic<bool> initialized{false};
    std::atomic<bool> in_flight{false};
    LockFreeQueue<KeyData> queue;
  };
  std::string api_key_;
  std::shared_ptr<FetchState> fetch_state_ = std::make_shared<FetchState>();
  taco::ScopedTask fetch_task_;
  KeyData key_data;
};

class APIKeyManager {
 public:
  enum class Status {
    OK,
    Loading,
    KeyNotSet,
    CouldNotIdentifyAccount,
    WaitingForMumbleCharacterName,
    AllKeysInvalid
  };

  bool empty();
  APIKey* GetKey(int idx);
  void AddKey(std::unique_ptr<APIKey>&& key);
  void RemoveKey(int idx);
  size_t size();
  APIKey* GetIdentifiedAPIKey();
  Status GetStatus();
  Status DisplayStatusText(gui::DrawAPI* API, gui::Font* font);
  void Initialize();
  void RebuildConfigValues();

 private:
  bool initialized_ = false;
  std::mutex key_mutex_;
  std::vector<std::unique_ptr<APIKey>> keys_;
};

APIKeyManager api_key_manager;
}  // namespace GW2
