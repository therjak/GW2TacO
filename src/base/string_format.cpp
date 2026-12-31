#include "src/base/string_format.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <codecvt>
#include <locale>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdarg>
#include <string>
#include <string_view>
#include <vector>

std::string_view whitespaces(" \t\f\v\n\r");

std::vector<std::string> Split(std::string_view input, std::string_view delim) {
  size_t start = 0;
  size_t end = 0;
  std::vector<std::string> out;

  while ((start = input.find_first_not_of(delim, end)) !=
         std::string_view::npos) {
    end = input.find_first_of(delim, start);
    out.emplace_back(input.substr(start, end - start));
  }
  return out;
}

std::vector<std::string> SplitByWhitespace(std::string_view input) {
  return Split(input, whitespaces);
}

std::string_view Trim(std::string_view s) {
  {
    auto it = std::find_if_not(s.begin(), s.end(),
                               [](unsigned char c) { return std::isspace(c); });
    s = s.substr(it - s.begin());
  }
  auto it = std::find_if_not(s.rbegin(), s.rend(),
                             [](unsigned char c) { return std::isspace(c); });
  return s.substr(0, s.rend() - it);
}

static const char* B64chars =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static const int B64index[256] = {
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  62, 63, 62, 62, 63, 52, 53, 54, 55, 56, 57,
    58, 59, 60, 61, 0,  0,  0,  0,  0,  0,  0,  0,  1,  2,  3,  4,  5,  6,
    7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
    25, 0,  0,  0,  0,  63, 0,  26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36,
    37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51};

const std::string B64Encode(const void* data, const size_t& len) {
  std::string result((len + 2) / 3 * 4, '=');
  auto p = static_cast<const unsigned char*>(data);
  auto str = result.data();
  size_t j = 0, pad = len % 3;
  const size_t last = len - pad;

  for (size_t i = 0; i < last; i += 3) {
    int n = static_cast<int>(p[i]) << 16 | static_cast<int>(p[i + 1]) << 8 |
            p[i + 2];
    str[j++] = B64chars[n >> 18];
    str[j++] = B64chars[n >> 12 & 0x3F];
    str[j++] = B64chars[n >> 6 & 0x3F];
    str[j++] = B64chars[n & 0x3F];
  }
  /// Set padding
  if (pad) {
    int n = --pad ? static_cast<int>(p[last]) << 8 | p[last + 1] : p[last];
    str[j++] = B64chars[pad ? n >> 10 & 0x3F : n >> 2];
    str[j++] = B64chars[pad ? n >> 4 & 0x03F : n << 4 & 0x3F];
    str[j++] = pad ? B64chars[n << 2 & 0x3F] : '=';
  }
  return result;
}

std::string B64Decode(const void* data, size_t len) {
  if (data == nullptr || len == 0) return "";

  const auto* p = static_cast<const unsigned char*>(data);
  while (len > 0 && p[len - 1] == '=') {
    --len;
  }
  if (len < 2) return "";

  const size_t full_groups = len / 4;
  const size_t rem = len % 4;
  const size_t extra_bytes = (rem >= 2) ? (rem - 1) : 0;
  std::string result(full_groups * 3 + extra_bytes, '\0');
  char* str = result.data();
  size_t j = 0;

  const size_t last = full_groups * 4;
  for (size_t i = 0; i < last; i += 4) {
    const uint32_t n = (static_cast<uint32_t>(B64index[p[i]]) << 18) |
                       (static_cast<uint32_t>(B64index[p[i + 1]]) << 12) |
                       (static_cast<uint32_t>(B64index[p[i + 2]]) << 6) |
                       static_cast<uint32_t>(B64index[p[i + 3]]);
    str[j++] = static_cast<char>((n >> 16) & 0xFF);
    str[j++] = static_cast<char>((n >> 8) & 0xFF);
    str[j++] = static_cast<char>(n & 0xFF);
  }
  if (rem >= 2) {
    uint32_t n = (static_cast<uint32_t>(B64index[p[last]]) << 18) |
                 (static_cast<uint32_t>(B64index[p[last + 1]]) << 12);
    str[j++] = static_cast<char>((n >> 16) & 0xFF);
    if (rem == 3) {
      n |= static_cast<uint32_t>(B64index[p[last + 2]]) << 6;
      str[j++] = static_cast<char>((n >> 8) & 0xFF);
    }
  }
  return result;
}

std::string B64Encode(std::string_view str64) {
  return B64Encode(str64.data(), str64.size());
}

std::string B64Decode(std::string_view str64) {
  return B64Decode(str64.data(), str64.size());
}

std::wstring string2wstring(std::string_view s) {
  if (s.empty()) return {};
#ifdef _WIN32
  int wchars_num =
      MultiByteToWideChar(CP_UTF8, 0, s.data(), s.size(), nullptr, 0);
  std::wstring wstr(wchars_num, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), s.size(), wstr.data(), wstr.size());
  return wstr;
#else
  std::mbstate_t state = std::mbstate_t();
  const char* src = s.data();
  size_t len = s.size();
  std::wstring result;
  result.reserve(len);
  const char* end = src + len;
  while (src < end) {
    wchar_t wc;
    size_t res = std::mbrtowc(&wc, src, end - src, &state);
    if (res == 0 || res == static_cast<size_t>(-1) || res == static_cast<size_t>(-2)) {
      break;
    }
    result.push_back(wc);
    src += res;
  }
  return result;
#endif
}

std::string wstring2string(std::wstring_view s) {
  if (s.empty()) return {};
#ifdef _WIN32
  int chars_num = WideCharToMultiByte(CP_UTF8, 0, s.data(), s.size(), nullptr,
                                      0, nullptr, nullptr);
  std::string str(chars_num, 0);
  WideCharToMultiByte(CP_UTF8, 0, s.data(), s.size(), str.data(), chars_num,
                      nullptr, nullptr);
  return str;
#else
  std::mbstate_t state = std::mbstate_t();
  std::string result;
  result.reserve(s.size() * 4);
  char buf[MB_CUR_MAX + 1];
  for (wchar_t wc : s) {
    size_t res = std::wcrtomb(buf, wc, &state);
    if (res != static_cast<size_t>(-1)) {
      result.append(buf, res);
    }
  }
  return result;
#endif
}

uint32_t CalculateHash(std::string_view s) {
  uint32_t Hash = 5381;

  if (s.empty()) return Hash;

  // djb2 hash
  for (const auto& c : s) {
    Hash = ((Hash << 5) + Hash) + c;
  }
  return Hash;
}
