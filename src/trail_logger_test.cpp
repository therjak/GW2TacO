#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "src/base/stream_reader.h"
#include "src/core2/device.h"
#include "src/core2/enums.h"
#include "src/core2/index_buffer.h"
#include "src/core2/vertex_buffer.h"
#include "src/util/miniz.h"

import math;
import taco.gw2_tactical;
import taco.trail_logger;

namespace {

class FakeVertexBuffer : public renderer::VertexBuffer {
 public:
  explicit FakeVertexBuffer(renderer::Device* device) : VertexBuffer(device) {}

  bool Create(const uint8_t* data, const uint32_t size) override {
    bytes_.assign(data, data + size);
    return true;
  }
  bool CreateDynamic(const uint32_t size) override {
    bytes_.resize(size);
    return true;
  }
  bool Update(const int32_t /*offset*/, const uint8_t* /*data*/,
              const uint32_t /*size*/) override {
    return true;
  }
  bool Lock(void** result, const uint32_t offset, const int32_t /*size*/,
            const int32_t /*flags*/) override {
    *result = bytes_.data() + offset;
    return true;
  }
  bool Lock(void** result) override {
    *result = bytes_.data();
    return true;
  }
  bool UnLock() override { return true; }
  void* GetHandle() override { return bytes_.data(); }

  size_t ByteSize() const { return bytes_.size(); }

 private:
  bool Apply(const uint32_t /*offset*/) override { return true; }
  std::vector<uint8_t> bytes_;
};

class FakeIndexBuffer : public renderer::IndexBuffer {
 public:
  explicit FakeIndexBuffer(renderer::Device* device) : IndexBuffer(device) {}

  bool Create(const uint32_t index_count, const uint32_t index_size) override {
    bytes_.resize(static_cast<size_t>(index_count) * index_size);
    return true;
  }
  bool Lock(void** result, const uint32_t /*index_offset*/,
            const int32_t /*index_count*/) override {
    *result = bytes_.data();
    return true;
  }
  bool Lock(void** result) override {
    *result = bytes_.data();
    return true;
  }
  bool UnLock() override { return true; }
  void* GetHandle() override { return bytes_.data(); }

  size_t ByteSize() const { return bytes_.size(); }

 private:
  bool Apply() override { return true; }
  std::vector<uint8_t> bytes_;
};

class FakeDevice : public renderer::Device {
 public:
  renderer::DeviceApi GetAPIType() override {
    return renderer::DeviceApi::kVulkan;
  }
  bool Initialize(renderer::WindowHandler* /*window*/,
                  const int32_t /*sample_count*/) override {
    return true;
  }
  bool DeviceOk() override { return true; }
  bool IsWindowed() override { return true; }
  void Resize(const int32_t /*x_res*/, const int32_t /*y_res*/) override {}
  void SetFullScreenMode(const bool /*full_screen*/, const int32_t /*x_res*/,
                         const int32_t /*y_res*/) override {}

  std::unique_ptr<renderer::Texture2D> CreateTexture2D(
      const int32_t /*x_res*/, const int32_t /*y_res*/,
      const uint8_t* /*data*/, const char /*bytes_per_pixel*/,
      const renderer::Format /*format*/,
      const bool /*render_target*/) override {
    return nullptr;
  }
  std::unique_ptr<renderer::Texture2D> CreateTexture2D(
      const uint8_t* /*data*/, const int32_t /*size*/) override {
    return nullptr;
  }

  std::unique_ptr<renderer::VertexBuffer> CreateVertexBuffer(
      const uint8_t* data, const int32_t size) override {
    ++vb_creations;
    last_vb_bytes = static_cast<size_t>(size);
    auto vb = std::make_unique<FakeVertexBuffer>(this);
    vb->Create(data, static_cast<uint32_t>(size));
    return vb;
  }
  std::unique_ptr<renderer::VertexBuffer> CreateVertexBufferDynamic(
      const int32_t size) override {
    auto vb = std::make_unique<FakeVertexBuffer>(this);
    vb->CreateDynamic(static_cast<uint32_t>(size));
    return vb;
  }
  std::unique_ptr<renderer::IndexBuffer> CreateIndexBuffer(
      const int32_t index_count, const int32_t index_size) override {
    ++ib_creations;
    last_ib_count = index_count;
    last_ib_index_size = index_size;
    auto ib = std::make_unique<FakeIndexBuffer>(this);
    ib->Create(static_cast<uint32_t>(index_count),
               static_cast<uint32_t>(index_size));
    return ib;
  }
  std::unique_ptr<renderer::VertexFormat> CreateVertexFormat(
      const std::vector<renderer::VertexAttribute>& /*attributes*/,
      renderer::VertexShader* /*vs*/) override {
    return nullptr;
  }

  bool SetRenderTarget(renderer::Texture2D* /*rt*/) override { return true; }
  bool SetViewport(const math::Rect& /*viewport*/) override { return true; }

  std::unique_ptr<renderer::VertexShader> CreateVertexShader(
      const char* /*code*/, int32_t /*code_size*/,
      std::string_view /*entry_function*/, std::string_view /*shader_version*/,
      std::string* /*error*/) override {
    return nullptr;
  }
  std::unique_ptr<renderer::PixelShader> CreatePixelShader(
      const char* /*code*/, int32_t /*code_size*/,
      std::string_view /*entry_function*/, std::string_view /*shader_version*/,
      std::string* /*error*/) override {
    return nullptr;
  }
  std::unique_ptr<renderer::VertexShader> CreateVertexShaderFromBlob(
      uint8_t* /*code*/, int32_t /*code_size*/) override {
    return nullptr;
  }
  std::unique_ptr<renderer::PixelShader> CreatePixelShaderFromBlob(
      uint8_t* /*code*/, int32_t /*code_size*/) override {
    return nullptr;
  }
  std::unique_ptr<renderer::GeometryShader> CreateGeometryShader(
      const char* /*code*/, int32_t /*code_size*/,
      std::string_view /*entry_function*/, std::string_view /*shader_version*/,
      std::string* /*error*/) override {
    return nullptr;
  }
  std::unique_ptr<renderer::DomainShader> CreateDomainShader(
      const char* /*code*/, int32_t /*code_size*/,
      std::string_view /*entry_function*/, std::string_view /*shader_version*/,
      std::string* /*error*/) override {
    return nullptr;
  }
  std::unique_ptr<renderer::HullShader> CreateHullShader(
      const char* /*code*/, int32_t /*code_size*/,
      std::string_view /*entry_function*/, std::string_view /*shader_version*/,
      std::string* /*error*/) override {
    return nullptr;
  }
  std::unique_ptr<renderer::ComputeShader> CreateComputeShader(
      const char* /*code*/, int32_t /*code_size*/,
      std::string_view /*entry_function*/, std::string_view /*shader_version*/,
      std::string* /*error*/) override {
    return nullptr;
  }
  std::unique_ptr<renderer::VertexShader> CreateVertexShader() override {
    return nullptr;
  }
  std::unique_ptr<renderer::PixelShader> CreatePixelShader() override {
    return nullptr;
  }
  std::unique_ptr<renderer::GeometryShader> CreateGeometryShader() override {
    return nullptr;
  }
  std::unique_ptr<renderer::DomainShader> CreateDomainShader() override {
    return nullptr;
  }
  std::unique_ptr<renderer::HullShader> CreateHullShader() override {
    return nullptr;
  }
  std::unique_ptr<renderer::ComputeShader> CreateComputeShader() override {
    return nullptr;
  }
  void SetShaderConstants(const renderer::ConstantBuffer* /*buffers*/) override {
  }
  std::unique_ptr<renderer::ConstantBuffer> CreateConstantBuffer() override {
    return nullptr;
  }
  std::unique_ptr<renderer::BlendState> CreateBlendState() override {
    return nullptr;
  }
  std::unique_ptr<renderer::DepthStencilState> CreateDepthStencilState()
      override {
    return nullptr;
  }
  std::unique_ptr<renderer::RasterizerState> CreateRasterizerState() override {
    return nullptr;
  }
  std::unique_ptr<renderer::SamplerState> CreateSamplerState() override {
    return nullptr;
  }

  bool BeginScene() override { return true; }
  bool EndScene() override { return true; }
  bool Clear(const bool /*clear_pixels*/, const bool /*clear_depth*/,
             const Color& /*color*/, const float /*depth*/,
             const int32_t /*stencil*/) override {
    return true;
  }
  bool Flip(bool /*vsync*/) override { return true; }
  bool DrawIndexedTriangles(int32_t /*count*/,
                            int32_t /*num_vertices*/) override {
    ++draw_calls;
    return true;
  }
  bool DrawIndexedLines(int32_t /*count*/, int32_t /*num_vertices*/) override {
    return true;
  }
  bool DrawTriangles(int32_t /*count*/) override { return true; }
  bool DrawLines(int32_t /*count*/) override { return true; }

  void ForceStateReset() override {}
  void TakeScreenShot(std::string_view /*filename*/) override {}
  void InitializeDebugAPI() override {}
  void CaptureCurrentFrame() override {}
  void BeginOcclusionQuery() override {}
  bool EndOcclusionQuery() override { return true; }
  void WaitRetrace() override {}

  int vb_creations = 0;
  int ib_creations = 0;
  int draw_calls = 0;
  size_t last_vb_bytes = 0;
  int32_t last_ib_count = 0;
  int32_t last_ib_index_size = 0;

 protected:
  void ResetPrivateResources() override {}
  bool InitAPI(void* /*window_handle*/, const bool /*full_screen*/,
               const int32_t /*x_res*/, const int32_t /*y_res*/,
               const int32_t /*sample_count*/,
               const int32_t /*refresh_rate*/) override {
    return true;
  }
  bool ApplyRenderState(const renderer::Sampler /*sampler*/,
                        const renderer::RenderState /*render_state*/,
                        const renderer::RenderStateValue /*value*/) override {
    return true;
  }
  bool SetNoVertexBuffer() override { return true; }
  bool CommitRenderStates() override { return true; }
};

std::vector<uint8_t> MakeTrailBytes(int32_t map_id,
                                    const std::vector<math::Vector3>& pts) {
  std::vector<uint8_t> out(8 + pts.size() * 12, 0);
  int32_t version = 0;
  std::memcpy(out.data(), &version, sizeof(int32_t));
  std::memcpy(out.data() + 4, &map_id, sizeof(int32_t));
  for (size_t i = 0; i < pts.size(); ++i) {
    float coords[3] = {pts[i].x, pts[i].y, pts[i].z};
    std::memcpy(out.data() + 8 + i * 12, coords, sizeof(coords));
  }
  return out;
}

class TrailLazyBuildTest : public ::testing::Test {
 protected:
  void SetUp() override {
    temp_dir_ = std::filesystem::temp_directory_path() /
                "gw2taco_trail_lazy_build_test";
    std::filesystem::create_directories(temp_dir_);
  }

  void TearDown() override {
    FlushZipDict();
    std::error_code ec;
    std::filesystem::remove_all(temp_dir_, ec);
  }

  std::filesystem::path temp_dir_;
};

TEST_F(TrailLazyBuildTest, ImportFromDiskDefersGpuBuildUntilEnsureBuilt) {
  const auto bytes = MakeTrailBytes(
      50, {{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 1.0f}});
  const auto trail_path = temp_dir_ / "test.trl";
  {
    std::FILE* fp = std::fopen(trail_path.string().c_str(), "wb");
    ASSERT_NE(fp, nullptr);
    ASSERT_EQ(std::fwrite(bytes.data(), 1, bytes.size(), fp), bytes.size());
    std::fclose(fp);
  }

  FakeDevice device;
  GW2Trail trail;
  ASSERT_TRUE(trail.Import(trail_path.string(), "", false));

  EXPECT_EQ(trail.map_, 50);
  EXPECT_FALSE(trail.IsBuilt());
  EXPECT_EQ(trail.trail_mesh_, nullptr);
  EXPECT_EQ(trail.idx_buf_, nullptr);
  EXPECT_EQ(device.vb_creations, 0);
  EXPECT_EQ(device.ib_creations, 0);

  EXPECT_FALSE(trail.EnsureBuilt(nullptr));
  EXPECT_FALSE(trail.IsBuilt());

  ASSERT_TRUE(trail.EnsureBuilt(&device));
  EXPECT_TRUE(trail.IsBuilt());
  EXPECT_NE(trail.trail_mesh_, nullptr);
  EXPECT_NE(trail.idx_buf_, nullptr);
  EXPECT_EQ(device.vb_creations, 1);
  EXPECT_EQ(device.ib_creations, 1);
  EXPECT_EQ(trail.length_, 6);
  EXPECT_EQ(device.last_vb_bytes, 6 * sizeof(GW2TrailVertex));
  EXPECT_EQ(device.last_ib_count, 12);
  EXPECT_EQ(device.last_ib_index_size, 4);

  // Second EnsureBuilt is a no-op.
  ASSERT_TRUE(trail.EnsureBuilt(&device));
  EXPECT_EQ(device.vb_creations, 1);
  EXPECT_EQ(device.ib_creations, 1);
}

TEST_F(TrailLazyBuildTest, ImportFromZipDefersExtractionAndGpuBuild) {
  const auto bytes = MakeTrailBytes(
      1203, {{1.0f, 2.0f, 3.0f}, {4.0f, 2.0f, 3.0f}, {4.0f, 2.0f, 7.0f},
             {8.0f, 2.0f, 7.0f}});
  const auto zip_path = temp_dir_ / "pack.taco";

  mz_zip_archive writer{};
  ASSERT_TRUE(mz_zip_writer_init_file(&writer, zip_path.string().c_str(), 0));
  ASSERT_TRUE(mz_zip_writer_add_mem(&writer, "Data/sample.trl", bytes.data(),
                                    bytes.size(), MZ_DEFAULT_COMPRESSION));
  ASSERT_TRUE(mz_zip_writer_finalize_archive(&writer));
  ASSERT_TRUE(mz_zip_writer_end(&writer));

  FakeDevice device;
  GW2Trail trail;
  // Also verify backslash path lookup inside zip archive.
  ASSERT_TRUE(trail.Import("Data\\sample.trl", zip_path.string(), false));

  EXPECT_EQ(trail.map_, 1203);
  EXPECT_FALSE(trail.IsBuilt());
  EXPECT_EQ(device.vb_creations, 0);
  EXPECT_EQ(device.ib_creations, 0);

  ASSERT_TRUE(trail.EnsureBuilt(&device));
  EXPECT_TRUE(trail.IsBuilt());
  EXPECT_EQ(device.vb_creations, 1);
  EXPECT_EQ(device.ib_creations, 1);
  EXPECT_EQ(trail.length_, 8);
  EXPECT_EQ(device.last_ib_count, 18);
}

TEST_F(TrailLazyBuildTest, ImportFromMemoryStreamDefersBuild) {
  auto bytes = MakeTrailBytes(
      99, {{0.0f, 0.0f, 0.0f}, {3.0f, 0.0f, 0.0f}, {3.0f, 0.0f, 3.0f}});
  StreamReaderMemory reader;
  ASSERT_NE(reader.Open(bytes.data(), static_cast<uint32_t>(bytes.size())), 0);

  FakeDevice device;
  GW2Trail trail;
  ASSERT_TRUE(trail.Import(reader, false));
  EXPECT_EQ(trail.map_, 99);
  EXPECT_FALSE(trail.IsBuilt());
  EXPECT_EQ(device.vb_creations, 0);

  ASSERT_TRUE(trail.EnsureBuilt(&device));
  EXPECT_TRUE(trail.IsBuilt());
  EXPECT_EQ(device.vb_creations, 1);
  EXPECT_EQ(device.ib_creations, 1);
}

TEST_F(TrailLazyBuildTest, SinglePointAndTruncatedTrailsHandledGracefully) {
  auto truncated = std::vector<uint8_t>{0, 0, 0, 0};
  StreamReaderMemory bad_reader;
  ASSERT_NE(
      bad_reader.Open(truncated.data(), static_cast<uint32_t>(truncated.size())),
      0);
  GW2Trail bad_trail;
  EXPECT_FALSE(bad_trail.Import(bad_reader, false));

  auto one_point = MakeTrailBytes(42, {{1.0f, 2.0f, 3.0f}});
  StreamReaderMemory short_reader;
  ASSERT_NE(short_reader.Open(one_point.data(),
                              static_cast<uint32_t>(one_point.size())),
            0);
  FakeDevice device;
  GW2Trail short_trail;
  ASSERT_TRUE(short_trail.Import(short_reader, false));
  EXPECT_EQ(short_trail.map_, 42);
  EXPECT_FALSE(short_trail.IsBuilt());
  EXPECT_FALSE(short_trail.EnsureBuilt(&device));
  EXPECT_TRUE(short_trail.IsBuilt());
  EXPECT_EQ(device.vb_creations, 0);
  EXPECT_EQ(device.ib_creations, 0);
}

}  // namespace
