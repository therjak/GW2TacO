module;
#include <windows.h>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#endif

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <memory>
#include <string>
#include <string_view>

#include "src/base/logger.h"
#include "src/base/ring_buffer.h"
#include "src/base/string_format.h"
#include "src/base/timer.h"

module taco.mumble_link;

import math;
import taco.app;
import taco.gw2_tactical;
import taco.overlay_config;
import taco.trail_logger;
import time;
import whiteboard;

using math::Rect;
using math::Vector2;
using math::Vector3;
using math::Vector4;

extern "C++" void ChangeUIScale(int size);

extern "C++" float GetUIScale() {
  switch (mumble_link.GetUISize()) {
    case 0:
      return 0.9f;
    case 2:
      return 1.111f;
    case 3:
      return 1.224f;
  }
  return 1.0;
}

extern "C++" float GetWindowTooSmallScale();

Rect GetMinimapRectangle() {
  int w = mumble_link.mini_map.compass_width;
  int h = mumble_link.mini_map.compass_height;

  Rect pos;
  Rect size = App->GetRoot()->GetClientRect();
  float scale = GetWindowTooSmallScale();

  pos.x1 = static_cast<int>(size.Width() - w * scale);
  pos.x2 = size.Width();

  if (mumble_link.GetIsMinimapTopRight()) {
    pos.y1 = 1;
    pos.y2 = static_cast<int>(h * scale + 1);
  } else {
    int delta = 37;
    switch (mumble_link.GetUISize()) {
      case 0:
        delta = 33;
        break;
      case 2:
        delta = 41;
        break;
      case 3:
        delta = 45;
        break;
    }

    pos.y1 = static_cast<int>(size.Height() - h * scale - delta * scale);
    pos.y2 = static_cast<int>(size.Height() - delta * scale);
  }

  return pos;
}

bool MumbleLink::Update() {
  bool just_connected = false;

  if (!lm_) {
#ifdef _WIN32
    HANDLE h_map_object =
        CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                           sizeof(LinkedMem), mumble_path.c_str());

    if (h_map_object == nullptr) {
      return false;
    }

    lm_ = static_cast<LinkedMem*>(MapViewOfFile(
        h_map_object, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(LinkedMem)));
    if (lm_ == nullptr) {
      CloseHandle(h_map_object);
      h_map_object = nullptr;
      return false;
    }
    just_connected = true;
#else
    std::vector<std::string> search_paths;

    // Check environment variable overrides first
    if (const char* env_path = std::getenv("GW2_MUMBLE_PATH")) {
      search_paths.emplace_back(env_path);
    }
    if (const char* env_path = std::getenv("MUMBLE_LINK_PATH")) {
      search_paths.emplace_back(env_path);
    }

    const std::string name =
        mumble_path.empty() ? "MumbleLink" : std::string(mumble_path);
    const std::string uid_str = std::to_string(getuid());

    // Standard POSIX paths
    search_paths.push_back("/dev/shm/" + name);
    search_paths.push_back("/dev/shm/" + name + "." + uid_str);
    search_paths.push_back("/" + name);
    search_paths.push_back("/" + name + "." + uid_str);
    search_paths.push_back("/dev/shm/qutim_mumblelink");
    search_paths.push_back("/qutim_mumblelink");

    // Flatpak-isolated /dev/shm paths
    std::error_code ec;
    if (std::filesystem::exists("/dev/shm", ec)) {
      for (const auto& entry :
           std::filesystem::directory_iterator("/dev/shm", ec)) {
        if (entry.is_directory(ec)) {
          const auto filename = entry.path().filename().string();
          if (filename.rfind("flatpak-", 0) == 0) {
            search_paths.push_back((entry.path() / name).string());
            search_paths.push_back(
                (entry.path() / (name + "." + uid_str)).string());
            search_paths.push_back(
                (entry.path() / "qutim_mumblelink").string());
          }
        }
      }
    }

    int fd = -1;
    for (const auto& path : search_paths) {
      if (path[0] == '/' && path.rfind("/dev/shm/", 0) != 0) {
        fd = shm_open(path.c_str(), O_RDONLY, 0600);
      } else {
        fd = open(path.c_str(), O_RDONLY);
      }
      if (fd >= 0) {
        Log_Nfo("[mumble] Connected to shared memory at: {}", path);
        break;
      }
    }

    if (fd < 0) {
      return false;
    }

    lm_ = static_cast<LinkedMem*>(
        mmap(nullptr, sizeof(LinkedMem), PROT_READ, MAP_SHARED, fd, 0));
    close(fd);
    if (lm_ == MAP_FAILED) {
      lm_ = nullptr;
      return false;
    }
    just_connected = true;
#endif
  }

  if (!lm_) {
    return false;
  }

  if (tick_ == lm_->ui_tick) {
    return false;
  } else {
    memcpy(&prev_data_, &last_data_, sizeof(LinkedMem));
    memcpy(&last_data_, lm_, sizeof(LinkedMem));

    tick_ = lm_->ui_tick;

    global_timer.Update();
    int32_t frametime = GetTime();
    frame_times_->Add(frametime - last_frame_time_);
    last_frame_time_ = frametime;
    frame_triggered = true;
  }

  float inter = 1.0;  // +( measurement - last_tick_time ) / last_tick_length;

  interpolation_ = inter;

  char_position_ = glm::mix(glm::make_vec3(prev_data_.f_avatar_position),
                            glm::make_vec3(last_data_.f_avatar_position),
                            inter);
  char_eye_ = glm::mix(glm::make_vec3(prev_data_.f_avatar_top),
                       glm::make_vec3(last_data_.f_avatar_top), 1.0f);
  cam_position_ = glm::mix(glm::make_vec3(prev_data_.f_camera_position),
                           glm::make_vec3(last_data_.f_camera_position), 1.0f);
  cam_up_ = glm::mix(glm::make_vec3(prev_data_.f_camera_top),
                     glm::make_vec3(last_data_.f_camera_top), 1.0f);
  cam_dir_ = glm::mix(glm::make_vec3(prev_data_.f_camera_front),
                      glm::make_vec3(last_data_.f_camera_front), inter);

  char_pos_changed_ = glm::make_vec3(prev_data_.f_avatar_position) !=
                      glm::make_vec3(last_data_.f_avatar_position);
  char_eye_changed_ = glm::make_vec3(prev_data_.f_avatar_top) !=
                      glm::make_vec3(last_data_.f_avatar_top);
  cam_pos_changed_ = glm::make_vec3(prev_data_.f_camera_position) !=
                     glm::make_vec3(last_data_.f_camera_position);
  cam_dir_changed_ = glm::make_vec3(prev_data_.f_camera_front) !=
                     glm::make_vec3(last_data_.f_camera_front);
  cam_up_changed_ = glm::make_vec3(prev_data_.f_camera_top) !=
                    glm::make_vec3(last_data_.f_camera_top);

  if (glm::length(glm::make_vec3(last_data_.f_avatar_position) -
                  glm::make_vec3(prev_data_.f_avatar_position)) >
      GameToWorldCoords(2000)) {
    FindClosestRouteMarkers(true);
  }

  int32_t oldmap_id = map_id_;
  map_id_ = -1;

#ifdef _WIN32
  std::wstring ident(lm_->identity, 255);
#else
  std::wstring ident;
  ident.reserve(256);
  for (size_t i = 0; i < 255 && lm_->identity[i] != 0; ++i) {
    ident.push_back(static_cast<wchar_t>(lm_->identity[i]));
  }
#endif
  auto id = ident.find(L"\"map_id\":");
  if (id != ident.npos) {
    std::swscanf(ident.substr(id).c_str(), L"\"map_id\":%d", &map_id_);
    if (oldmap_id != map_id_) FindClosestRouteMarkers(true);
  } else {
    id = ident.find(L"\"map_id\": ");
    if (id != ident.npos) {
      std::swscanf(ident.substr(id).c_str(), L"\"map_id\": %d", &map_id_);
      if (oldmap_id != map_id_) FindClosestRouteMarkers(true);
    }
  }

  GlobalDoTrailLogging(map_id_, glm::make_vec3(last_data_.f_avatar_position));

  int32_t old_ui_size = ui_size_;

  id = ident.find(L"\"uisz\":");
  if (id != ident.npos) {
    std::swscanf(ident.substr(id).c_str(), L"\"uisz\":%d", &ui_size_);
    if (old_ui_size != ui_size_) {
      ChangeUIScale(ui_size_);
    }
  } else {
    id = ident.find(L"\"uisz\": ");
    if (id != ident.npos) {
      std::swscanf(ident.substr(id).c_str(), L"\"uisz\": %d", &ui_size_);
      if (old_ui_size != ui_size_) {
        ChangeUIScale(ui_size_);
      }
    }
  }

  if (just_connected) {
    ChangeUIScale(ui_size_);
  }

  id = ident.find(L"\"world_id\":");
  if (id != ident.npos) {
    std::swscanf(ident.substr(id).c_str(), L"\"world_id\":%d", &world_id_);
  } else {
    id = ident.find(L"\"world_id\": ");
    if (id != ident.npos) {
      std::swscanf(ident.substr(id).c_str(), L"\"world_id\": %d", &world_id_);
    }
  }

  auto* ctx = reinterpret_cast<MumbleContext*>(last_data_.context);

  map_type_ = ctx->map_type;
  map_instance_ = ctx->shard_id;

  if (is_map_open_ != (ctx->ui_state & 0x01)) {
    last_map_change_time_ = global_timer.GetTime();
  }

  is_map_open_ = (ctx->ui_state & 0x01);
  is_minimap_top_right_ = (ctx->ui_state & (0x01 << 1)) != 0;
  is_minimap_rotating_ = (ctx->ui_state & (0x01 << 2)) != 0;

  game_has_focus_ = (ctx->ui_state & (0x01 << 3)) != 0;
  is_pvp_ = (ctx->ui_state & (0x01 << 4)) != 0;
  textbox_has_focus_ = (ctx->ui_state & (0x01 << 5)) != 0;
  is_in_combat_ = (ctx->ui_state & (0x01 << 6)) != 0;

  float scale = GetUIScale();

  if (!is_map_open_) {
    mini_map.compass_width = static_cast<int>(ctx->compass_width * scale);
    mini_map.compass_height = static_cast<int>(ctx->compass_height * scale);
    mini_map.compass_rotation = ctx->compass_rotation;
    mini_map.player_x = ctx->player_x;
    mini_map.player_y = ctx->player_y;
    mini_map.map_center_x = ctx->map_center_x;
    mini_map.map_center_y = ctx->map_center_y;
    mini_map.map_scale = ctx->map_scale;
  } else {
    big_map.compass_width = static_cast<int>(ctx->compass_width * scale);
    big_map.compass_height = static_cast<int>(ctx->compass_height * scale);
    big_map.compass_rotation = ctx->compass_rotation;
    big_map.player_x = ctx->player_x;
    big_map.player_y = ctx->player_y;
    big_map.map_center_x = ctx->map_center_x;
    big_map.map_center_y = ctx->map_center_y;
    big_map.map_scale = ctx->map_scale;
  }

  last_gw2_process_id = ctx->process_id;

  id = ident.find(L"\"name\":");
  if (id != ident.npos && id + 8 <= ident.size()) {
    auto end = ident.substr(id + 8).find(L'\"');
    if (end != ident.npos) {
      char_name = wstring2string(ident.substr(id + 8, end));
      char_id_hash_ = CalculateHash(char_name);
    } else {
      char_name = "";
      char_id_hash_ = 0;
    }
  } else {
    id = ident.find(L"\"name\": ");
    if (id != ident.npos && id + 9 <= ident.size()) {
      auto end = ident.substr(id + 9).find(L'\"');
      if (end != ident.npos) {
        char_name = wstring2string(ident.substr(id + 9, end));
        char_id_hash_ = CalculateHash(char_name);
      } else {
        char_name = "";
        char_id_hash_ = 0;
      }
    } else {
      char_name = "";
      char_id_hash_ = 0;
    }
  }

  fov_ = 0;

  id = ident.find(L"\"fov\":");
  if (id != ident.npos) {
    std::swscanf(ident.substr(id).c_str(), L"\"fov\":%f", &fov_);
  } else {
    id = ident.find(L"\"fov\": ");
    if (id != ident.npos) {
      std::swscanf(ident.substr(id).c_str(), L"\"fov\": %f", &fov_);
    }
  }

  glm::mat4 cam = glm::lookAtLH(cam_position_, cam_position_ + cam_dir_,
                                glm::vec3(0.0f, 1.0f, 0.0f));

  glm::mat4 cami = glm::inverse(cam);

  for (int x = 0; x < kAvgCamCounter - 1; x++) {
    cam_char_dist_[x] = cam_char_dist_[x + 1];
  }
  cam_char_dist_[kAvgCamCounter - 1] = cam * Vector4(char_position_, 1.0f);

  Vector4 avg_cam_char_dist(0, 0, 0, 0);

  for (const auto& x : cam_char_dist_) avg_cam_char_dist += x;

  avg_cam_char_dist /= static_cast<float>(kAvgCamCounter);
  averaged_char_position_ = cami * avg_cam_char_dist;
  averaged_char_position_ /= averaged_char_position_.w;

  if (!GetConfigValue("SmoothCharacterPos")) {
    averaged_char_position_ =
        Vector4(char_position_.x, char_position_.y, char_position_.z, 1.0f);
  }

  return true;
}

float MumbleLink::GetFrameRate() {
  int32_t frame_time_acc = 0;
  int32_t frame_count = 0;
  for (int32_t x = 0; x < 60; x++) {
    if (frame_times_->NumItems() < x) break;
    frame_time_acc += (*frame_times_)[frame_times_->NumItems() - 1 - x];
    frame_count++;
  }

  if (!frame_count) return 0;
  if (!frame_time_acc) return 9999;
  return 1000.0f / (frame_time_acc / static_cast<float>(frame_count));
}

MumbleLink::MumbleLink(std::string_view mumble_path)
    : frame_times_(std::make_unique<RingBuffer<int32_t, 60>>()),
      last_frame_time_(GetTime()),
      mumble_path(mumble_path) {}

MumbleLink::~MumbleLink() = default;

bool MumbleLink::IsValid() {
  return lm_ != nullptr && last_gw2_process_id != 0;
}

glm::mat4 CompassData::BuildTransformationMatrix(const Rect& mini_rect,
                                                 bool ignore_rotation) {
  Vector2 map_offset =
      Vector2(WorldToGameCoords(mumble_link.GetCharPosition().x),
              WorldToGameCoords(mumble_link.GetCharPosition().z));

  float rotation = ignore_rotation ? 0 : compass_rotation;

  Vector2 offset = -math::Rotate2D(
      (Vector2(map_center_x, map_center_y) - Vector2(player_x, player_y)) *
          GetWindowTooSmallScale(),
      Vector2(0, 0), rotation);

  glm::mat4 mini_map_trafo(1.0f);
  mini_map_trafo = glm::translate(
      mini_map_trafo, glm::vec3(static_cast<float>(mini_rect.Center().x),
                                static_cast<float>(mini_rect.Center().y), 0.0f));
  mini_map_trafo =
      glm::scale(mini_map_trafo, glm::vec3(1.0f) / map_scale * GetUIScale());
  mini_map_trafo =
      glm::translate(mini_map_trafo, glm::vec3(offset.x, offset.y, 0.0f));
  mini_map_trafo = glm::scale(mini_map_trafo, glm::vec3(1.0f / 24.0f));
  mini_map_trafo =
      glm::rotate(mini_map_trafo, rotation, glm::vec3(0.0f, 0.0f, 1.0f));
  mini_map_trafo = glm::scale(mini_map_trafo, glm::vec3(1.0f, -1.0f, 1.0f));
  mini_map_trafo = glm::translate(
      mini_map_trafo, glm::vec3(-map_offset.x, -map_offset.y, 0.0f));
  mini_map_trafo *= glm::mat4(1 / 0.0254f, 0, 0, 0,  //
                              0, 0, 0, 0,            //
                              0, 1 / 0.0254f, 0, 0,  //
                              0, 0, 0, 1);

  return mini_map_trafo;
}
