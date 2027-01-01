module;

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "src/base/logger.h"
#include "src/core2/core2_config.h"
#include "src/core2/device.h"
#include "src/core2/resource.h"
#include "src/core2/texture.h"

module whiteboard;

import :atlas;
import math;

using math::Point;
using math::Rect;
using math::Size;

namespace gui {

static std::atomic<AtlasHandle> atlas_handle{1};

AtlasNode::AtlasNode() = default;

AtlasNode::~AtlasNode() = default;

Rect& AtlasNode::GetArea() { return area_; }

AtlasNode* AtlasNode::AddNode(int32_t width, int32_t height) {
  AtlasNode* NewNode = nullptr;
  if (children_[0]) {
    NewNode = children_[0]->AddNode(width, height);
    return NewNode ? NewNode : children_[1]->AddNode(width, height);
  }

  if (occupied_ || area_.Width() < width || area_.Height() < height) {
    return nullptr;
  }

  if (area_.Width() == width && area_.Height() == height) {
    occupied_ = true;
    return this;
  }

  children_[0] = std::make_unique<AtlasNode>();
  children_[1] = std::make_unique<AtlasNode>();

  if (area_.Width() - width > area_.Height() - height) {
    children_[0]->area_ = Rect(area_.x1, area_.y1, area_.x1 + width, area_.y2);
    children_[1]->area_ = Rect(area_.x1 + width, area_.y1, area_.x2, area_.y2);
  } else {
    children_[0]->area_ = Rect(area_.x1, area_.y1, area_.x2, area_.y1 + height);
    children_[1]->area_ = Rect(area_.x1, area_.y1 + height, area_.x2, area_.y2);
  }

  return children_[0]->AddNode(width, height);
}

AtlasImage* AtlasNode::GetImage() { return image_; }

AtlasImage::AtlasImage()
    : image_(nullptr),
      x_res_(0),
      y_res_(0),
      handle_(atlas_handle.fetch_add(1, std::memory_order_relaxed)),
      required_(false) {}

namespace {

bool ComputeRgbaBufferSize(int32_t width, int32_t height, size_t* out_size) {
  if (width <= 0 || height <= 0) return false;
  const uint64_t pixels =
      static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
  if (pixels > std::numeric_limits<size_t>::max() / 4) return false;
  *out_size = static_cast<size_t>(pixels * 4);
  return true;
}

}  // namespace

AtlasImage::AtlasImage(const uint8_t* SourceImage, int32_t SrcXRes,
                       int32_t SrcYRes, const Rect& Source)
    : image_(nullptr),
      x_res_(0),
      y_res_(0),
      handle_(atlas_handle.fetch_add(1, std::memory_order_relaxed)),
      required_(false) {
  if (!SourceImage || SrcXRes <= 0 || SrcYRes <= 0) {
    return;
  }

  if (Source.x1 < 0 || Source.y1 < 0 || Source.x2 > SrcXRes ||
      Source.y2 > SrcYRes) {
    Log_Err("[gui] Atlas source image out of bounds, failed to add image");
    return;
  }

  if (Source.x2 <= Source.x1 || Source.y2 <= Source.y1) {
    return;
  }

  const int32_t width = Source.x2 - Source.x1;
  const int32_t height = Source.y2 - Source.y1;
  size_t byte_size = 0;
  if (!ComputeRgbaBufferSize(width, height, &byte_size)) {
    return;
  }

  x_res_ = width;
  y_res_ = height;

  image_ = std::make_unique<uint8_t[]>(byte_size);
  memset(image_.get(), 0, byte_size);

  uint8_t* dst = image_.get();
  const size_t src_stride = static_cast<size_t>(SrcXRes);

  for (int32_t y = 0; y < y_res_; y++) {
    const size_t src_y = static_cast<size_t>(y + Source.y1);
    for (int32_t x = 0; x < x_res_; x++) {
      const size_t k = (static_cast<size_t>(x + Source.x1) + src_y * src_stride) * 4;
      dst[0] = SourceImage[k + 0];
      dst[1] = SourceImage[k + 1];
      dst[2] = SourceImage[k + 2];
      dst[3] = SourceImage[k + 3];
      dst += 4;
    }
  }
}

AtlasImage::~AtlasImage() = default;

AtlasHandle AtlasImage::GetHandle() { return handle_; }

uint8_t* AtlasImage::GetImage() { return image_.get(); }

Size AtlasImage::GetSize() const { return Size(x_res_, y_res_); }

void AtlasImage::TagRequired() { required_ = true; }

void AtlasImage::ClearRequired() { required_ = false; }

bool AtlasImage::IsRequired() { return required_; }

Atlas::Atlas(int32_t XSize, int32_t YSize)
    : x_res_(XSize),
      y_res_(YSize),
      image_(nullptr),
      atlas_(nullptr),
      texture_update_needed_(false),
      root_(std::make_unique<AtlasNode>()) {
  size_t byte_size = 0;
  if (ComputeRgbaBufferSize(x_res_, y_res_, &byte_size)) {
    image_ = std::make_unique<uint8_t[]>(byte_size);
    memset(image_.get(), 0, byte_size);
  } else {
    x_res_ = 0;
    y_res_ = 0;
  }
  FlushCache();
  root_->area_ = Rect(0, 0, x_res_, y_res_);
  root_->occupied_ = false;

  uint8_t White[4 * 4];
  memset(&White[0], 0xff, 4 * 4);

  {
    std::lock_guard<std::mutex> lockGuard(mtx_);
    auto img = std::make_unique<AtlasImage>(&White[0], 2, 2, Rect(0, 0, 2, 2));
    white_pixel_ = img.get();
    image_storage_[img->GetHandle()] = std::move(img);
  }

  Rect r;
  RequestImageUse(white_pixel_->GetHandle(), &r);
  white_pixel_position_ = r.TopLeft();
}

Atlas::~Atlas() {
  std::lock_guard<std::mutex> lockGuard(mtx_);
  dictionary_.clear();
  FlushCache();
  root_.reset();
  image_storage_.clear();
}

bool Atlas::PackImage(AtlasImage* img) {
  if (!img || !image_ || !root_) return false;
  uint8_t* source = img->GetImage();
  if (!source) return false;

  // Log_Dbg("Packing Image {:d}",img->GetHandle());

  FlushCache();
  const Size s = img->GetSize();

  AtlasNode* n = root_->AddNode(s.x, s.y);
  if (!n) {
    Log_Warn("[gui] Atlas full. Image can't be added.");
    return false;
  }

  const size_t atlas_row_bytes = static_cast<size_t>(x_res_) * 4;
  const size_t src_row_bytes = static_cast<size_t>(s.x) * 4;
  uint8_t* target = image_.get() +
                    static_cast<size_t>(n->area_.y1) * atlas_row_bytes +
                    static_cast<size_t>(n->area_.x1) * 4;

  for (int32_t y = 0; y < s.y; y++) {
    memcpy(target, source, src_row_bytes);
    target += atlas_row_bytes;
    source += src_row_bytes;
  }

  const AtlasHandle Handle = img->GetHandle();

  n->image_ = img;
  dictionary_[Handle] = n;
  img->TagRequired();

  texture_update_needed_ = true;

  return img->GetHandle() != 0;
}

bool Atlas::InitializeTexture(renderer::Device* Device) {
  if (!Device) return false;
  std::lock_guard<std::mutex> lockGuard(mtx_);
  if (!image_) return false;
  atlas_ = Device->CreateTexture2D(x_res_, y_res_, image_.get());
  return atlas_.operator bool();
}

AtlasHandle Atlas::AddImage(uint8_t* i, int32_t xs, int32_t ys, const Rect& a) {
  if (!i || xs <= 0 || ys <= 0) {
    return 0;
  }
  if (a.x1 < 0 || a.y1 < 0 || a.x2 > xs || a.y2 > ys) {
    Log_Err("[gui] Atlas source image out of bounds, failed to add image");
    return 0;
  }
  if (a.x2 <= a.x1 || a.y2 <= a.y1) {
    return 0;
  }

  std::lock_guard<std::mutex> lockGuard(mtx_);

  auto img = std::make_unique<AtlasImage>(i, xs, ys, a);
  const auto h = img->GetHandle();
  image_storage_[img->GetHandle()] = std::move(img);
  return h;
}

bool Atlas::UpdateTexture() {
  // Log_Dbg("Atlas Texture Update Request");
  std::lock_guard<std::mutex> lockGuard(mtx_);

  if (!texture_update_needed_) return true;

  // Log_Dbg("Updating Atlas Texture");

  if (!atlas_ || !atlas_->Update(image_.get(), x_res_, y_res_, 4)) return false;

  texture_update_needed_ = false;
  return true;
}

int SortImageStorage(AtlasImage* const& a, AtlasImage* const& b) {
  const Size ra = a->GetSize();
  const Size rb = b->GetSize();

  const int32_t w = rb.x - ra.x;
  const int32_t h = rb.y - ra.y;

  if (w != 0) return w;
  return h;
}

bool Atlas::Optimize(bool DebugMode) {
  // rearranges the atlas in a more optimal fashion and removes unused

  Log_Dbg("[gui] Optimizing Atlas");

  std::lock_guard<std::mutex> lockGuard(mtx_);

  size_t byte_size = 0;
  if (!image_ || !ComputeRgbaBufferSize(x_res_, y_res_, &byte_size)) {
    return false;
  }

  memset(image_.get(), 0, byte_size);

  if (DebugMode) {
    for (auto& x : image_storage_) {
      const auto handle = x.second->GetHandle();
      if (dictionary_.find(handle) != dictionary_.end()) {
        x.second->TagRequired();
      }
    }
  }

  root_ = std::make_unique<AtlasNode>();
  root_->area_ = Rect(0, 0, x_res_, y_res_);
  root_->occupied_ = false;

  dictionary_.clear();
  FlushCache();

  if (!white_pixel_ || !PackImage(white_pixel_)) {
    return false;
  }
  white_pixel_->TagRequired();

  Rect r;
  RequestImageUseLocked(white_pixel_->GetHandle(), &r);
  white_pixel_position_ = r.TopLeft() + Point(1, 1);
  texture_update_needed_ = true;

  std::vector<AtlasImage*> images;
  for (auto& x : image_storage_) {
    if (x.second.get() != white_pixel_ && x.second->IsRequired()) {
      images.push_back(x.second.get());
    }
  }

  std::sort(images.begin(), images.end(),
            [](const AtlasImage* a, const AtlasImage* b) {
              const Size ra = a->GetSize();
              const Size rb = b->GetSize();
              // As sort creates an ascending order and we want the largest
              // first, return true if a > b.
              if (ra.x != rb.x) return ra.x > rb.x;
              return ra.y > rb.y;
            });

  for (auto& x : images) {
    if (!PackImage(x)) {
      return false;
    }
  }

  return true;
}

void Atlas::DeleteImage(const AtlasHandle h) {
  std::lock_guard<std::mutex> lockGuard(mtx_);

  if (white_pixel_ && h == white_pixel_->GetHandle()) {
    return;
  }

  // Detach from node, dictionary, and cache before erasing from image_storage_
  // so no node or cache entry can reference a freed AtlasImage.
  AtlasNode* n = GetNodeCached(h);
  if (n) {
    n->image_ = nullptr;
    dictionary_.erase(h);
  }
  FlushCache();
  image_storage_.erase(h);
}

renderer::Texture2D* Atlas::GetTexture() {
  std::lock_guard<std::mutex> lockGuard(mtx_);
  return atlas_.get();
}

Size Atlas::GetSize(AtlasHandle h) {
  std::lock_guard<std::mutex> lockGuard(mtx_);
  AtlasNode* n = GetNodeCached(h);
  if (n) return n->GetArea().Size();

  auto it = image_storage_.find(h);
  if (it != image_storage_.end()) return it->second->GetSize();

  return Size(0, 0);
}

bool Atlas::RequestImageUse(AtlasHandle h, Rect* r) {
  std::lock_guard<std::mutex> lockGuard(mtx_);
  return RequestImageUseLocked(h, r);
}

bool Atlas::RequestImageUseLocked(AtlasHandle h, Rect* r) {
  if (!r) return false;
  if (!h) {
    *r = Rect(0, 0, 0, 0);
    return true;
  }

  AtlasNode* n = GetNodeCached(h);

  if (!n) {
    // image not on atlas, add it
    auto it = image_storage_.find(h);
    if (it != image_storage_.end()) {
      if (PackImage(it->second.get())) {
        n = GetNodeCached(h);
      }
    }

    if (!n) {
      *r = Rect(0, 0, 0, 0);
      return false;
    }
  }

  // need to tag image as required HERE
  if (n->GetImage()) {
    n->GetImage()->TagRequired();
  }
  *r = n->area_;

  return true;
}

Point Atlas::GetWhitePixelUV() {
  std::lock_guard<std::mutex> lockGuard(mtx_);
  return white_pixel_position_;
}

void Atlas::ClearImageUsageflags() {
  std::lock_guard<std::mutex> lockGuard(mtx_);
  for (auto& x : image_storage_) x.second->ClearRequired();
}

void Atlas::FlushCache() {
  for (auto& x : atlas_cache_) {
    x = AtlasCacheElement{};
  }
}

AtlasNode* Atlas::GetNodeCached(AtlasHandle Handle) {
  const int32_t idx = Handle & (kAtlasCacheSize - 1);

  if (atlas_cache_[idx].handle == Handle) return atlas_cache_[idx].node;

  AtlasNode* n = nullptr;
  auto it = dictionary_.find(Handle);
  if (it != dictionary_.end()) {
    n = it->second;
  }

  atlas_cache_[idx].handle = Handle;
  atlas_cache_[idx].node = n;

  return n;
}

bool Atlas::Reset() {
  std::lock_guard<std::mutex> lockGuard(mtx_);

  root_ = std::make_unique<AtlasNode>();
  root_->area_ = Rect(0, 0, x_res_, y_res_);
  root_->occupied_ = false;

  dictionary_.clear();
  FlushCache();
  white_pixel_->TagRequired();

  if (!PackImage(white_pixel_)) return false;

  Rect r;
  RequestImageUseLocked(white_pixel_->GetHandle(), &r);
  white_pixel_position_ = r.TopLeft() + Point(1, 1);

  texture_update_needed_ = true;
  return true;
}

bool Atlas::Resize(renderer::Device* Device, int32_t XSize, int32_t YSize) {
  if (!Device) return false;
  size_t byte_size = 0;
  if (!ComputeRgbaBufferSize(XSize, YSize, &byte_size)) return false;

  std::lock_guard<std::mutex> lockGuard(mtx_);

  root_.reset();
  image_.reset();
  atlas_.reset();

  FlushCache();
  x_res_ = XSize;
  y_res_ = YSize;

  image_ = std::make_unique<uint8_t[]>(byte_size);
  memset(image_.get(), 0, byte_size);

  root_ = std::make_unique<AtlasNode>();
  root_->area_ = Rect(0, 0, x_res_, y_res_);
  root_->occupied_ = false;

  dictionary_.clear();
  white_pixel_->TagRequired();

  atlas_ = Device->CreateTexture2D(x_res_, y_res_, image_.get());
  if (!atlas_) return false;

  if (!PackImage(white_pixel_)) return false;

  Rect r;
  RequestImageUseLocked(white_pixel_->GetHandle(), &r);
  white_pixel_position_ = r.TopLeft() + Point(1, 1);

  return true;
}

}  // namespace gui
