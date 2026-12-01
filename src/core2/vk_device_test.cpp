#include <gtest/gtest.h>

#include <cstdint>
#include <iterator>

#include "src/core2/enums.h"
#include "src/core2/vk_device.h"
#include "src/core2/vk_shaders.h"

namespace renderer {

namespace {
constexpr uint32_t kSpirvMagic = 0x07230203u;
}  // namespace

TEST(VulkanDeviceTest, APITypeIsVulkan) {
  VulkanDevice device;
  EXPECT_EQ(device.GetAPIType(), DeviceApi::kVulkan);
  EXPECT_FALSE(device.DeviceOk());
  EXPECT_TRUE(device.IsWindowed());
}

TEST(VulkanShaderTest, PrecompiledUiShadersHaveValidSpirvHeader) {
  EXPECT_GT(std::size(vk_shaders::kUiVertSpirv), 5u);
  EXPECT_EQ(vk_shaders::kUiVertSpirv[0], kSpirvMagic);

  EXPECT_GT(std::size(vk_shaders::kUiFragSpirv), 5u);
  EXPECT_EQ(vk_shaders::kUiFragSpirv[0], kSpirvMagic);
}

TEST(VulkanShaderTest, PrecompiledTrailShadersHaveValidSpirvHeader) {
  EXPECT_GT(std::size(vk_shaders::kTrailVertSpirv), 5u);
  EXPECT_EQ(vk_shaders::kTrailVertSpirv[0], kSpirvMagic);

  EXPECT_GT(std::size(vk_shaders::kTrailFragSpirv), 5u);
  EXPECT_EQ(vk_shaders::kTrailFragSpirv[0], kSpirvMagic);
}

}  // namespace renderer
