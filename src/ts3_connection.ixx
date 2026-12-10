module;
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#include "src/base/socket.h"

export module taco.ts3connection;

export class TS3Connection {
 public:
  struct TS3Client {
    int32_t client_id = 0;
    int32_t channel_id = 0;
    std::string name;
    int32_t talk_status = 0;
    int32_t input_muted = 0;
    int32_t output_muted = 0;

    uint64_t last_talk_time = 0;
  };

  struct TS3Channel {
    int32_t id = 0;
    int32_t parent_id = 0;
    int32_t order = 0;
    std::string name;
  };

  struct TS3Schandler {
    int32_t id = 0;
    bool connected = false;
    int32_t my_client_id = 0;
    bool client_id_invalid = true;
    std::unordered_map<int32_t, TS3Channel> channels;
    std::unordered_map<int32_t, TS3Client> clients;
    std::string name;
  };

  struct CommandResponse {
    std::vector<std::string> lines;
    int32_t error_code = -1;
    std::string message;
  };

  TS3Connection();
  virtual ~TS3Connection();

  void Tick();
  bool IsConnected();
  std::string Unescape(std::string_view string);

  std::unordered_map<int32_t, TS3Schandler> handlers_;
  bool authenticated_ = false;

 private:
  bool TryConnect();
  void TryValidateClientID();
  void InitConnection();
  void ProcessNotifications();
  void WorkerLoop(std::stop_token stop_token);
  void PollOnce();
  void PublishSnapshot();
  CommandResponse SendCommand(std::string_view message);
  void ProcessNotification(std::string_view s);
  void ProcessChannelList(std::string_view channeldata, int32_t handler);
  void ProcessClientList(std::string_view clientdata, int32_t handler);
  std::string ReadLine();

  CSocket connection_;
  int32_t current_handler_id_ = 1;
  int32_t last_ping_time_ = 0;

  std::unordered_map<int32_t, TS3Schandler> worker_handlers_;
  bool worker_authenticated_ = false;

  std::mutex state_mutex_;
  std::unordered_map<int32_t, TS3Schandler> pending_handlers_;
  bool pending_authenticated_ = false;
  bool snapshot_dirty_ = false;
  std::string api_key_;

  std::atomic<bool> connected_{false};
  std::condition_variable_any cv_;
  std::jthread worker_;
};

export TS3Connection teamspeak_connection;
