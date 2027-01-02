// SPDX-License-Identifier: Apache-2.0
module;

#include <plog/Appenders/RollingFileAppender.h>
#include <plog/Formatters/TxtFormatter.h>
#include <plog/Init.h>
#include <plog/Log.h>

#ifdef _WIN32
#include <plog/Appenders/DebugOutputAppender.h>
#else
#include <plog/Appenders/ColorConsoleAppender.h>
#endif

#include <atomic>
#include <mutex>
#include <source_location>
#include <string>
#include <string_view>

module logger;

namespace {

plog::Severity ToPlogSeverity(LogVerbosity verbosity) {
  switch (verbosity) {
    case LogVerbosity::kError:
      return plog::error;
    case LogVerbosity::kWarning:
      return plog::warning;
    case LogVerbosity::kInfo:
      return plog::info;
    case LogVerbosity::kDebug:
      return plog::debug;
    case LogVerbosity::kNone:
    default:
      return plog::none;
  }
}

std::mutex& InitMutex() {
  static std::mutex mutex;
  return mutex;
}

std::atomic<LogVerbosity> g_max_verbosity{LogVerbosity::kNone};
bool g_is_open = false;
plog::RollingFileAppender<plog::TxtFormatter>* g_file_appender = nullptr;

}  // namespace

void InitLogging(std::string_view log_file_path, LogVerbosity verbosity) {
  std::scoped_lock lock(InitMutex());
  const std::string path(log_file_path);

  static plog::RollingFileAppender<plog::TxtFormatter> file_appender(
      path.c_str(), 0, 0);
  g_file_appender = &file_appender;
#ifdef _WIN32
  static plog::DebugOutputAppender<plog::TxtFormatter> platform_appender;
#else
  static plog::ColorConsoleAppender<plog::TxtFormatter> platform_appender(
      plog::streamStdErr);
#endif

  static bool initialized = false;
  if (!initialized) {
    plog::init(plog::debug, &file_appender).addAppender(&platform_appender);
    initialized = true;
  } else {
    file_appender.setFileName(path.c_str());
  }
  g_is_open = true;
  g_max_verbosity.store(verbosity, std::memory_order_release);
}

void CloseLogging() {
  std::scoped_lock lock(InitMutex());
  g_is_open = false;
  g_max_verbosity.store(LogVerbosity::kNone, std::memory_order_release);
  if (g_file_appender) {
    g_file_appender->setFileName("");
  }
}

void SetLogVerbosity(LogVerbosity verbosity) {
  std::scoped_lock lock(InitMutex());
  if (!g_is_open) {
    return;
  }
  g_max_verbosity.store(verbosity, std::memory_order_release);
}

bool IsLogEnabled(LogVerbosity verbosity) {
  if (verbosity == LogVerbosity::kNone) {
    return false;
  }
  return verbosity <= g_max_verbosity.load(std::memory_order_acquire);
}

void LogMessage(LogVerbosity verbosity, std::string_view message,
                std::source_location loc) {
  if (!IsLogEnabled(verbosity)) {
    return;
  }
  auto* instance = plog::get();
  if (!instance) {
    return;
  }
  plog::Record record(ToPlogSeverity(verbosity), loc.function_name(),
                      loc.line(), loc.file_name(), nullptr, 0);
  record << message;
  (*instance) += record;
}
