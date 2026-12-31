#include "src/base/image_decompressor.h"

#include <cstddef>
#include <cstring>
#include <limits>
#include <memory>

#include "src/base/logger.h"
#include "src/util/stb_image.h"

std::unique_ptr<uint8_t[]> DecompressImage(const uint8_t* ImageData,
                                           int32_t ImageDataSize,
                                           int32_t* XSize, int32_t* YSize) {
  if (!ImageData || ImageDataSize <= 0) return nullptr;
  int x = 0;
  int y = 0;
  int channels = 0;
  uint8_t* data =
      stbi_load_from_memory(ImageData, ImageDataSize, &x, &y, &channels, 4);
  if (!data) {
    Log_Err("[base] DecompressImage failed: {:s}", stbi_failure_reason());
    return nullptr;
  }
  if (x <= 0 || y <= 0 ||
      static_cast<size_t>(x) >
          std::numeric_limits<size_t>::max() / 4 / static_cast<size_t>(y)) {
    stbi_image_free(data);
    Log_Err("[base] DecompressImage invalid dimensions: {}x{}", x, y);
    return nullptr;
  }
  if (XSize) *XSize = x;
  if (YSize) *YSize = y;
  const size_t byte_count =
      static_cast<size_t>(x) * static_cast<size_t>(y) * 4;
  auto image = std::make_unique<uint8_t[]>(byte_count);
  std::memcpy(image.get(), data, byte_count);
  stbi_image_free(data);
  return image;
}
