// SPDX-License-Identifier: Apache-2.0
module;

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

export module string_hash;

export namespace base {

struct TransparentStringHash {
  using is_transparent = void;

  size_t operator()(std::string_view sv) const noexcept {
    return std::hash<std::string_view>{}(sv);
  }
  size_t operator()(const std::string& s) const noexcept {
    return std::hash<std::string_view>{}(s);
  }
  size_t operator()(const char* s) const noexcept {
    return std::hash<std::string_view>{}(s);
  }
};

}  // namespace base
