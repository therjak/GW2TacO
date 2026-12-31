// SPDX-License-Identifier: Apache-2.0
module;

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module file_io;

export namespace base {

std::optional<std::vector<uint8_t>> ReadFileBytes(std::string_view filename);
std::optional<std::string> ReadFileString(std::string_view filename);
bool WriteFileBytes(std::string_view filename, std::span<const uint8_t> data);
bool WriteFileString(std::string_view filename, std::string_view data);

}  // namespace base
