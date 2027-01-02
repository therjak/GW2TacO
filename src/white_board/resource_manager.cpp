module;

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "src/base/logger.h"
#include "src/base/string_format.h"
#include "src/core2/device.h"
#include "src/util/png_decompressor.h"

module whiteboard;

import :atlas;
import :font;
import :resource_manager;
import :skin;
import file_io;
import math;
import xml;

using math::Point;
using math::Rect;

namespace gui {

namespace {

SkinElementBehavior ParseSkinElementBehavior(int32_t value) {
  switch (value) {
    case static_cast<int32_t>(
        SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT):
      return SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT;
    case static_cast<int32_t>(SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH):
      return SkinElementBehavior::WB_SKINBEHAVIOR_STRETCH;
    case static_cast<int32_t>(SkinElementBehavior::WB_SKINBEHAVIOR_TILE):
      return SkinElementBehavior::WB_SKINBEHAVIOR_TILE;
    default:
      Log_Warn(
          "[gui] Invalid skin element behavior {:d}, defaulting to "
          "pixel-correct",
          value);
      return SkinElementBehavior::WB_SKINBEHAVIOR_PIXELCORRECT;
  }
}

}  // namespace

ResourceManager::ResourceManager() : skin_(std::make_unique<Skin>()) {}

ResourceManager::~ResourceManager() { Clear(); }

bool ResourceManager::InitializeAtlas(renderer::Device* device, int32_t width,
                                      int32_t height) {
  auto atlas = std::make_unique<Atlas>(width, height);
  if (!atlas->InitializeTexture(device)) {
    Log_Err("[gui] Error creating UI Texture Atlas");
    return false;
  }
  SetAtlas(std::move(atlas));
  return true;
}

void ResourceManager::SetAtlas(std::unique_ptr<Atlas> atlas) {
  if (atlas.get() == atlas_.get()) return;
  fonts_.clear();
  default_font_ = nullptr;
  atlas_ = std::move(atlas);
}

bool ResourceManager::InitFont(std::string_view font_name,
                               FontDescription* font_desc) {
  if (!font_desc) return false;

  auto font = std::make_unique<gui::Font>(atlas_.get());
  if (!font->Initialize(font_desc)) {
    return false;
  }

  auto it = fonts_.find(font_name);
  const bool replacing_default =
      (it != fonts_.end() && it->second.get() == default_font_);

  if (!default_font_ || replacing_default) {
    default_font_ = font.get();
  }

  if (it != fonts_.end()) {
    it->second = std::move(font);
  } else {
    fonts_.emplace(std::string(font_name), std::move(font));
  }

  return true;
}

Font* ResourceManager::GetFont(std::string_view font_name) const {
  auto it = fonts_.find(font_name);
  if (it != fonts_.end()) {
    return it->second.get();
  }
  Log_Warn("[gui] Font {:s} not found, falling back to default font",
           font_name);
  return default_font_;
}

bool ResourceManager::SetDefaultFont(std::string_view font_name) {
  auto it = fonts_.find(font_name);
  if (it == fonts_.end()) return false;
  default_font_ = it->second.get();
  return true;
}

bool ResourceManager::LoadSkin(std::string_view xml_data,
                               std::span<const int> enabled_glyphs) {
  if (!atlas_ || !skin_) return false;
  xml::XMLDocument doc;
  if (!doc.LoadFromString(xml_data)) return false;
  if (!doc.GetDocumentNode().GetChildCount("whiteboardskin")) return false;

  xml::XMLNode root = doc.GetDocumentNode().GetChild("whiteboardskin");

  for (int32_t x = 0; x < root.GetChildCount("image"); x++) {
    xml::XMLNode n = root.GetChild("image", x);
    auto img = n.GetAttributeAsString("image");
    auto data = B64Decode(img);

    std::unique_ptr<uint8_t[]> image;
    int32_t x_res = 0, y_res = 0;
    if (DecompressPNG(reinterpret_cast<unsigned char*>(data.data()),
                      data.size(), &image, &x_res, &y_res)) {
      ARGBtoABGR(image.get(), x_res, y_res);
      ClearZeroAlpha(image.get(), x_res, y_res);

      for (int32_t y = 0; y < n.GetChildCount("element"); y++) {
        xml::XMLNode e = n.GetChild("element", y);

        Rect r2;
        e.GetAttributeAsInteger("x1", &r2.x1);
        e.GetAttributeAsInteger("y1", &r2.y1);
        e.GetAttributeAsInteger("x2", &r2.x2);
        e.GetAttributeAsInteger("y2", &r2.y2);

        Point b(0, 0);
        e.GetAttributeAsInteger("x-behavior", &b.x);
        e.GetAttributeAsInteger("y-behavior", &b.y);

        const AtlasHandle h = atlas_->AddImage(image.get(), x_res, y_res, r2);
        skin_->AddElement(e.GetAttributeAsString("name"), h,
                          ParseSkinElementBehavior(b.x),
                          ParseSkinElementBehavior(b.y));
      }
    }
  }

  for (int32_t x = 0; x < root.GetChildCount("mosaic"); x++) {
    xml::XMLNode m = root.GetChild("mosaic", x);

    Rect r2;
    m.GetAttributeAsInteger("overshootx1", &r2.x1);
    m.GetAttributeAsInteger("overshooty1", &r2.y1);
    m.GetAttributeAsInteger("overshootx2", &r2.x2);
    m.GetAttributeAsInteger("overshooty2", &r2.y2);

    skin_->AddMosaic(m.GetAttributeAsString("name"),
                     m.GetAttributeAsString("description"), r2.x1, r2.y1, r2.x2,
                     r2.y2);
  }

  for (int32_t x = 0; x < root.GetChildCount("font"); x++) {
    xml::XMLNode n = root.GetChild("font", x);

    auto name = n.GetAttributeAsString("name");
    auto img = n.GetAttributeAsString("image");
    auto bin = n.GetAttributeAsString("binary");

    auto data_img = B64Decode(img);
    auto data_bin = B64Decode(bin);

    int32_t x_res = 0, y_res = 0;
    std::unique_ptr<uint8_t[]> image;
    if (DecompressPNG(reinterpret_cast<unsigned char*>(data_img.data()),
                      data_img.size(), &image, &x_res, &y_res)) {
      ARGBtoABGR(image.get(), x_res, y_res);
      auto fd = std::make_unique<FontDescription>();
      if (fd->LoadBMFontBinary(
              reinterpret_cast<unsigned char*>(data_bin.data()),
              data_bin.size(), image.get(), x_res, y_res, enabled_glyphs)) {
        InitFont(name, fd.get());
      } else if (fd->LoadBMFontText(
                     reinterpret_cast<unsigned char*>(data_bin.data()),
                     data_bin.size(), image.get(), x_res, y_res,
                     enabled_glyphs)) {
        InitFont(name, fd.get());
      }
    }
  }

  return true;
}

bool ResourceManager::LoadSkinFromFile(std::string_view file_name,
                                       std::span<const int> enabled_glyphs) {
  auto content = base::ReadFileString(file_name);
  if (!content) {
    Log_Err("[gui] Error loading Skin: file '{:s}' not found", file_name);
    return false;
  }

  const bool ok = LoadSkin(*content, enabled_glyphs);
  if (ok) Log_Nfo("[gui] Successfully loaded Skin '{:s}'", file_name);
  return ok;
}

void ResourceManager::Clear() {
  fonts_.clear();
  default_font_ = nullptr;
  skin_.reset();
  atlas_.reset();
}

}  // namespace gui
