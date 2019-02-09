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
#include <unistd.h>

#include <functional>
#include <string>
#include <vector>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/stringprintf.h>
#include <android-base/strings.h>
#include <android-base/unique_fd.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>

#include "fuse_sdcard_provider.h"
#include "fuse_sideload.h"
#include "otautil/print_sha1.h"

TEST(FuseBlockMapTest, build_block_map) {
  TemporaryFile fake_block_device;
  std::vector<std::string> lines = {
    fake_block_device.path, "10000 4096", "3", "10 11", "20 21", "22 23",
  };

  TemporaryFile temp_file;
  android::base::WriteStringToFile(android::base::Join(lines, '\n'), temp_file.path);
  auto block_map_data = BlockMapData::ParseBlockMap(temp_file.path);

  ASSERT_TRUE(block_map_data);
  ASSERT_EQ(10000, block_map_data.file_size_);
  ASSERT_EQ(4096, block_map_data.block_size_);
  ASSERT_EQ(RangeSet({ { 10, 11 }, { 20, 21 }, { 22, 23 } }), block_map_data.ranges_);
}

TEST(FuseBlockMapTest, construct_read_ranges) {
  TemporaryFile fake_block_device;

  BlockMapData block_map_data0(fake_block_device.fd, 4096, 4096, RangeSet({ { 10, 11 } }));
  std::vector<std::pair<uint64_t, uint64_t>> expected = { { 40960, 45056 } };
  ASSERT_EQ(expected, block_map_data0.ConstructReadRanges(0, 4096));
  expected = {};
  ASSERT_EQ(expected, block_map_data0.ConstructReadRanges(1, 1));

  BlockMapData block_map_data1(fake_block_device.fd, 4096, 12288,
                               RangeSet({ { 10, 11 }, { 20, 21 }, { 30, 31 } }));
  expected = { { 81920, 81921 } };
  ASSERT_EQ(expected, block_map_data1.ConstructReadRanges(1, 1));
  expected = { { 81920, 86016 }, { 122880, 123784 } };
  ASSERT_EQ(expected, block_map_data1.ConstructReadRanges(1, 5000));

  BlockMapData block_map_data2(fake_block_device.fd, 4096, 20000,
                               RangeSet({ { 10, 11 }, { 20, 24 } }));
  expected = { { 86016, 97824 } };
  ASSERT_EQ(expected, block_map_data2.ConstructReadRanges(2, 11808));
}

TEST(FuseBlockMapTest, read_through_fuse) {
  std::string content;
  for (char c = 0; c < 10; c++) {
    content += std::string(4096, c);
  }
  TemporaryFile temp_file;
  ASSERT_TRUE(android::base::WriteStringToFile(content, temp_file.path));

  std::vector<std::string> lines = {
    temp_file.path, "20000 4096", "2", "1 3", "5 8",
  };
  TemporaryFile block_map;
  ASSERT_TRUE(android::base::WriteStringToFile(android::base::Join(lines, '\n'), block_map.path));

  auto read_func = [](const std::string& mount_point) {
    std::string path = mount_point + "/package.zip";

    std::string value;
    android::base::ReadFileToString(path, &value);

    LOG(ERROR) << "value size " << value.size();
    std::string expected = std::string(4096, 1) + std::string(4096, 2) + std::string(4096, 5) +
                           std::string(4096, 6) + std::string(3616, 7);
    return expected == value;
  };

  ASSERT_TRUE(
      StartFuseAndHandleCallBack(block_map.path, "/data/tmp", 10, start_block_map_fuse, read_func));
}

static void get_file_sha1(const std::string& path, uint64_t file_size, std::string* result) {
  SHA_CTX ctx;
  SHA1_Init(&ctx);

  android::base::unique_fd fd(open(path.c_str(), O_RDONLY));
  ASSERT_NE(-1, fd);

  char buffer[32768];
  uint64_t remaining = file_size;
  while (remaining > 0) {
    uint64_t to_read = std::min<uint64_t>(remaining, sizeof(buffer));
    ASSERT_TRUE(android::base::ReadFully(fd, &buffer, to_read));
    SHA1_Update(&ctx, buffer, to_read);

    remaining -= to_read;
  }
  uint8_t digest[SHA_DIGEST_LENGTH];
  SHA1_Final(digest, &ctx);

  *result = print_sha1(digest);
}

TEST(FuseBlockMapTest, read_large_files_through_fuse) {
  std::string path = "/data/local/test.zip";

  struct stat sb;
  ASSERT_EQ(0, stat(path.c_str(), &sb));
  uint64_t file_size = sb.st_size;

  std::vector<std::string> lines = {
    path,
    android::base::StringPrintf("%" PRIu64 " 4096", file_size),
    "1",
    android::base::StringPrintf("0 %" PRIu64 "", (file_size - 1) / 4096 + 1),
  };
  TemporaryFile block_map;
  ASSERT_TRUE(android::base::WriteStringToFile(android::base::Join(lines, '\n'), block_map.path));

  std::string expected_sha1;
  get_file_sha1(path, file_size, &expected_sha1);

  auto read_func = [&expected_sha1, &file_size](const std::string& mount_point) {
    std::string package_name = mount_point + "/package.zip";
    /*
        android::base::unique_fd package_fd(open(package_name.c_str(), O_RDONLY));
        if (package_fd == -1) return false;

        std::string value(1000, 0);
        if (!android::base::ReadFullyAtOffset(package_fd, value.data(), 1000, 3000000000)) {
          GTEST_LOG_(ERROR) << "Failed to read at " << 3000000000;
          return false;
        }
    */
    std::string calculated;
    get_file_sha1(package_name, file_size, &calculated);

    return expected_sha1 == calculated;
  };

  ASSERT_TRUE(
      StartFuseAndHandleCallBack(block_map.path, "/data/tmp", 10, start_block_map_fuse, read_func));
}
