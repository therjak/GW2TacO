// SPDX-License-Identifier: Apache-2.0
#include "src/base/string_format.h"

#include <gtest/gtest.h>

#include <string>

namespace {

TEST(StringFormatTest, Base64StandardVectors) {
  EXPECT_EQ(B64Encode(""), "");
  EXPECT_EQ(B64Encode("f"), "Zg==");
  EXPECT_EQ(B64Encode("fo"), "Zm8=");
  EXPECT_EQ(B64Encode("foo"), "Zm9v");
  EXPECT_EQ(B64Encode("foob"), "Zm9vYg==");
  EXPECT_EQ(B64Encode("fooba"), "Zm9vYmE=");
  EXPECT_EQ(B64Encode("foobar"), "Zm9vYmFy");

  EXPECT_EQ(B64Decode(""), "");
  EXPECT_EQ(B64Decode("Zg=="), "f");
  EXPECT_EQ(B64Decode("Zm8="), "fo");
  EXPECT_EQ(B64Decode("Zm9v"), "foo");
  EXPECT_EQ(B64Decode("Zm9vYg=="), "foob");
  EXPECT_EQ(B64Decode("Zm9vYmE="), "fooba");
  EXPECT_EQ(B64Decode("Zm9vYmFy"), "foobar");
}

TEST(StringFormatTest, Base64DecodeShortAndUnpaddedInputs) {
  // Inputs that previously triggered out-of-bounds reads in B64Decode.
  EXPECT_EQ(B64Decode("A"), "");
  EXPECT_EQ(B64Decode("="), "");
  EXPECT_EQ(B64Decode("=="), "");
  EXPECT_EQ(B64Decode("===="), "");
  EXPECT_EQ(B64Decode("Zg"), "f");
  EXPECT_EQ(B64Decode("Zm8"), "fo");
  EXPECT_EQ(B64Decode("Zm9vA"), "foo");
  EXPECT_EQ(B64Decode("Zm9vYg"), "foob");
  EXPECT_EQ(B64Decode("Zm9vYmE"), "fooba");
}

TEST(StringFormatTest, Base64BinaryRoundTrip) {
  std::string all_bytes(256, '\0');
  for (int i = 0; i < 256; ++i) {
    all_bytes[i] = static_cast<char>(i);
  }
  EXPECT_EQ(B64Decode(B64Encode(all_bytes)), all_bytes);
}

}  // namespace
