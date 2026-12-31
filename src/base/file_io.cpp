// SPDX-License-Identifier: Apache-2.0
module;

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "src/base/logger.h"

module file_io;

namespace base {
namespace {

struct FileCloser {
  void operator()(std::FILE* file) const noexcept { std::fclose(file); }
};

using FileHandle = std::unique_ptr<std::FILE, FileCloser>;

FileHandle OpenFile(std::string_view filename, const char* mode) {
  std::string path(filename);
  return FileHandle(std::fopen(path.c_str(), mode));
}

template <typename Container>
std::optional<Container> ReadFileImpl(std::string_view filename) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(std::filesystem::path(filename), ec) ||
      ec) {
    return std::nullopt;
  }

  FileHandle file = OpenFile(filename, "rb");
  if (!file) {
    return std::nullopt;
  }

  if (std::fseek(file.get(), 0, SEEK_END) != 0) {
    return std::nullopt;
  }
  const long size = std::ftell(file.get());
  if (size < 0 || std::fseek(file.get(), 0, SEEK_SET) != 0) {
    return std::nullopt;
  }

  Container data(static_cast<size_t>(size), typename Container::value_type{});
  if (size > 0 &&
      std::fread(data.data(), 1, data.size(), file.get()) != data.size()) {
    return std::nullopt;
  }
  return data;
}

}  // namespace

std::optional<std::vector<uint8_t>> ReadFileBytes(std::string_view filename) {
  return ReadFileImpl<std::vector<uint8_t>>(filename);
}

std::optional<std::string> ReadFileString(std::string_view filename) {
  return ReadFileImpl<std::string>(filename);
}

bool WriteFileBytes(std::string_view filename, std::span<const uint8_t> data) {
  FileHandle file = OpenFile(filename, "wb");
  if (!file) {
    Log_Err("[writer] Error opening file '{:s}': {:s}", filename,
            std::strerror(errno));
    return false;
  }

  if (!data.empty() &&
      std::fwrite(data.data(), 1, data.size(), file.get()) != data.size()) {
    Log_Err("[writer] Error writing file '{:s}': {:s}", filename,
            std::strerror(errno));
    return false;
  }

  if (std::fclose(file.release()) != 0) {
    Log_Err("[writer] Error closing file '{:s}': {:s}", filename,
            std::strerror(errno));
    return false;
  }
  return true;
}

bool WriteFileString(std::string_view filename, std::string_view data) {
  return WriteFileBytes(
      filename,
      std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(data.data()),
                               data.size()));
}

}  // namespace base
