module;

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "src/core2/device.h"

export module whiteboard:resource_manager;

import :atlas;
import :font;
import :skin;
import string_hash;

namespace gui {

class ResourceManager {
 public:
  ResourceManager();
  ~ResourceManager();
  ResourceManager(const ResourceManager&) = delete;
  ResourceManager& operator=(const ResourceManager&) = delete;

  bool InitializeAtlas(renderer::Device* device, int32_t width = 2048,
                       int32_t height = 2048);
  void SetAtlas(std::unique_ptr<Atlas> atlas) { atlas_ = std::move(atlas); }
  [[nodiscard]] Atlas* GetAtlas() const { return atlas_.get(); }
  [[nodiscard]] Skin* GetSkin() const { return skin_.get(); }

  bool InitFont(std::string_view font_name, FontDescription* font_desc);
  [[nodiscard]] Font* GetFont(std::string_view font_name) const;
  [[nodiscard]] Font* GetDefaultFont() const { return default_font_; }
  bool SetDefaultFont(std::string_view font_name);

  bool LoadSkin(std::string_view xml_data,
                std::span<const int> enabled_glyphs = {});
  bool LoadSkinFromFile(std::string_view file_name,
                        std::span<const int> enabled_glyphs = {});

  void Clear();

 private:
  std::unique_ptr<Skin> skin_;
  std::unordered_map<std::string, std::unique_ptr<Font>,
                     base::TransparentStringHash, std::equal_to<>>
      fonts_;
  std::unique_ptr<Atlas> atlas_;
  Font* default_font_ = nullptr;
};

}  // namespace gui
