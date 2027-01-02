// SPDX-License-Identifier: Apache-2.0
module;

#include <concepts>
#include <cstdint>
#include <format>
#include <source_location>
#include <string_view>
#include <utility>

export module logger;

export enum class LogVerbosity : uint8_t {
  kNone = 0,
  kError = 1,
  kWarning = 2,
  kInfo = 3,
  kDebug = 4,
};

export struct FormatString {
  std::string_view fmt;
  std::source_location loc;

  template <typename T>
    requires std::convertible_to<const T&, std::string_view>
  constexpr FormatString(
      const T& s,
      std::source_location l = std::source_location::current()) noexcept
      : fmt(s), loc(l) {}
};

export void InitLogging(std::string_view log_file_path,
                        LogVerbosity verbosity = LogVerbosity::kDebug);

export void CloseLogging();

export void SetLogVerbosity(LogVerbosity verbosity);

export bool IsLogEnabled(LogVerbosity verbosity);

export void LogMessage(LogVerbosity verbosity, std::string_view message,
                       std::source_location loc = std::source_location::current());

export template <class... Args>
inline void Log(LogVerbosity verbosity, FormatString fmt, Args&&... args) {
  if (!IsLogEnabled(verbosity)) {
    return;
  }
  LogMessage(verbosity, std::vformat(fmt.fmt, std::make_format_args(args...)),
             fmt.loc);
}

export template <class... Args>
inline void Log_Err(FormatString fmt, Args&&... args) {
  Log(LogVerbosity::kError, fmt, std::forward<Args>(args)...);
}

export template <class... Args>
inline void Log_Warn(FormatString fmt, Args&&... args) {
  Log(LogVerbosity::kWarning, fmt, std::forward<Args>(args)...);
}

export template <class... Args>
inline void Log_Nfo(FormatString fmt, Args&&... args) {
  Log(LogVerbosity::kInfo, fmt, std::forward<Args>(args)...);
}

export template <class... Args>
inline void Log_Dbg(FormatString fmt, Args&&... args) {
  Log(LogVerbosity::kDebug, fmt, std::forward<Args>(args)...);
}
