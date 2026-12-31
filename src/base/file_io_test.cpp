// SPDX-License-Identifier: Apache-2.0
#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

import file_io;

namespace base {
namespace {

class FileIoTest : public ::testing::Test {
 protected:
  void SetUp() override {
    const auto* info =
        ::testing::UnitTest::GetInstance()->current_test_info();
    temp_dir_ = std::filesystem::temp_directory_path() /
                (std::string("gw2taco_file_io_test_") + info->name());
    std::filesystem::create_directories(temp_dir_);
  }

  void TearDown() override {
    std::error_code ec;
    std::filesystem::remove_all(temp_dir_, ec);
  }

  std::filesystem::path temp_dir_;
};

TEST_F(FileIoTest, WriteAndReadBytesRoundTrip) {
  const auto path = (temp_dir_ / "data.bin").string();
  const std::vector<uint8_t> expected = {0x00, 0x01, 0x7f, 0x80, 0xff};

  ASSERT_TRUE(WriteFileBytes(path, expected));
  auto actual = ReadFileBytes(path);
  ASSERT_TRUE(actual.has_value());
  EXPECT_EQ(*actual, expected);
}

TEST_F(FileIoTest, WriteAndReadStringRoundTrip) {
  const auto path = (temp_dir_ / "note.txt").string();
  const std::string expected = "line1\r\nline2\n";

  ASSERT_TRUE(WriteFileString(path, expected));
  auto actual = ReadFileString(path);
  ASSERT_TRUE(actual.has_value());
  EXPECT_EQ(*actual, expected);
}

TEST_F(FileIoTest, EmptyFileRoundTrip) {
  const auto path = (temp_dir_ / "empty.bin").string();

  ASSERT_TRUE(WriteFileBytes(path, {}));
  auto bytes = ReadFileBytes(path);
  ASSERT_TRUE(bytes.has_value());
  EXPECT_TRUE(bytes->empty());

  auto text = ReadFileString(path);
  ASSERT_TRUE(text.has_value());
  EXPECT_TRUE(text->empty());
}

TEST_F(FileIoTest, MissingFileReturnsNullopt) {
  const auto path = (temp_dir_ / "does_not_exist.bin").string();
  EXPECT_FALSE(ReadFileBytes(path).has_value());
  EXPECT_FALSE(ReadFileString(path).has_value());
}

TEST_F(FileIoTest, DirectoryReturnsNullopt) {
  const auto path = temp_dir_.string();
  EXPECT_FALSE(ReadFileBytes(path).has_value());
  EXPECT_FALSE(ReadFileString(path).has_value());
}

}  // namespace
}  // namespace base
