/*
 * Copyright (C) 2018 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <inttypes.h>

#include <android-base/file.h>
#include <android-base/stringprintf.h>
#include <android-base/strings.h>
#include <android-base/unique_fd.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>
#include <bootloader_message/bootloader_message.h>

#include "install.h"
#include "otautil/print_sha1.h"


static void WriteFile(const std::string& path, size_t size) {
  const std::string pattern = "DEAD";
  std::string content;
  while (content.size() < size) {
    content += pattern;
  }

  ASSERT_TRUE(android::base::WriteStringToFile(content, path));
}

TEST(FuseBlockMapTest, read_wipe_package) {
  TemporaryFile temp_file;

  WriteFile(temp_file.path, 1000*1024);

  std::string package_content;
  ASSERT_TRUE(android::base::ReadFileToString(temp_file.path, &package_content));
  //std::vector<uint8_t> content_buffer(package_content.begin(), package_content.end());
  //uint8_t digest[SHA_DIGEST_LENGTH];
  //SHA1(content_buffer.data(), content_buffer.size(), digest);

  std::string err;
  ASSERT_TRUE(write_wipe_package(package_content, &err));

  std::string read_package;
  ASSERT_TRUE(read_wipe_package(&read_package, package_content.size(), &err));
  ASSERT_EQ(package_content, read_package);
}