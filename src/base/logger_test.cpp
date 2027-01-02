// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

import logger;

namespace {

std::string ReadFile(const std::filesystem::path& path) {
  std::ifstream in(path);
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

}  // namespace

TEST(LoggerTest, WritesFormattedMessagesAndRespectsVerbosity) {
  const auto log_path =
      std::filesystem::temp_directory_path() / "gw2taco_logger_test.log";
  std::filesystem::remove(log_path);

  InitLogging(log_path.string(), LogVerbosity::kDebug);

  Log_Err("error code {}", 42);
  Log_Warn("warning msg {:s}", "test");
  Log_Nfo("info value {}", 7);
  Log_Dbg("debug detail");

  SetLogVerbosity(LogVerbosity::kWarning);
  EXPECT_TRUE(IsLogEnabled(LogVerbosity::kError));
  EXPECT_TRUE(IsLogEnabled(LogVerbosity::kWarning));
  EXPECT_FALSE(IsLogEnabled(LogVerbosity::kInfo));
  EXPECT_FALSE(IsLogEnabled(LogVerbosity::kDebug));

  Log_Nfo("suppressed info");
  Log_Dbg("suppressed debug");
  LogMessage(LogVerbosity::kNone, "suppressed none");
  Log_Warn("visible warning");

  const std::string content = ReadFile(log_path);
  EXPECT_NE(content.find("error code 42"), std::string::npos);
  EXPECT_NE(content.find("warning msg test"), std::string::npos);
  EXPECT_NE(content.find("info value 7"), std::string::npos);
  EXPECT_NE(content.find("debug detail"), std::string::npos);
  EXPECT_NE(content.find("visible warning"), std::string::npos);
  EXPECT_EQ(content.find("suppressed info"), std::string::npos);
  EXPECT_EQ(content.find("suppressed debug"), std::string::npos);
  EXPECT_EQ(content.find("suppressed none"), std::string::npos);

  CloseLogging();
  std::filesystem::remove(log_path);
}

TEST(LoggerTest, ThreadSafeConcurrentLogging) {
  const auto log_path =
      std::filesystem::temp_directory_path() / "gw2taco_logger_mt_test.log";
  std::filesystem::remove(log_path);

  InitLogging(log_path.string(), LogVerbosity::kInfo);

  constexpr int kThreads = 4;
  constexpr int kMessagesPerThread = 25;
  std::vector<std::thread> threads;
  threads.reserve(kThreads);
  for (int t = 0; t < kThreads; ++t) {
    threads.emplace_back([t]() {
      for (int i = 0; i < kMessagesPerThread; ++i) {
        Log_Nfo("thread {} msg {}", t, i);
      }
    });
  }
  for (auto& thread : threads) {
    thread.join();
  }

  const std::string content = ReadFile(log_path);
  for (int t = 0; t < kThreads; ++t) {
    EXPECT_NE(content.find("thread " + std::to_string(t) + " msg 0"),
              std::string::npos);
    EXPECT_NE(content.find("thread " + std::to_string(t) + " msg 24"),
              std::string::npos);
  }

  CloseLogging();
  std::filesystem::remove(log_path);
}
