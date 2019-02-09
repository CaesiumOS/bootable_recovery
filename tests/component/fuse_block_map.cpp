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

#include "fuse_sdcard_provider.h"
#include "fuse_sideload.h"
#include "install.h"

TEST(FuseBlockMapTest, build_block_map) {
  TemporaryFile fake_block_device;
  std::vector<std::string> lines = {
    fake_block_device.path, "10000 4096", "3", "10 11", "20 21", "22 23",
  };

  TemporaryFile temp_file;
  android::base::WriteStringToFile(android::base::Join(lines, '\n'), temp_file.path);
  auto block_map_data = BlockMapDataReader::ParseBlockMap(temp_file.path);

  ASSERT_TRUE(block_map_data);
  ASSERT_EQ(10000, block_map_data->file_size());
  ASSERT_EQ(4096, block_map_data->block_size());
  ASSERT_EQ(RangeSet({ { 10, 11 }, { 20, 21 }, { 22, 23 } }), block_map_data->ranges());
}

TEST(FuseBlockMapTest, construct_read_ranges) {
  TemporaryFile fake_block_device;

  BlockMapDataReader block_map_data0(fake_block_device.fd, 4096, 4096, RangeSet({ { 10, 11 } }));
  std::vector<std::pair<uint64_t, uint64_t>> expected = { { 40960, 45056 } };
  ASSERT_EQ(expected, block_map_data0.ConstructReadRanges(0, 4096));
  expected = {};
  ASSERT_EQ(expected, block_map_data0.ConstructReadRanges(50000, 1));

  BlockMapDataReader block_map_data1(fake_block_device.fd, 4096, 12288,
                                     RangeSet({ { 10, 11 }, { 20, 21 }, { 30, 31 } }));
  expected = { { 81920, 81921 } };
  ASSERT_EQ(expected, block_map_data1.ConstructReadRanges(4096, 1));
  expected = { { 81920, 86016 }, { 122880, 123784 } };
  ASSERT_EQ(expected, block_map_data1.ConstructReadRanges(4096, 5000));

  BlockMapDataReader block_map_data2(fake_block_device.fd, 4096, 20000,
                                     RangeSet({ { 10, 11 }, { 20, 24 } }));
  expected = { { 86015, 96015 } };
  ASSERT_EQ(expected, block_map_data2.ConstructReadRanges(8191, 10000));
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

    std::string expected = std::string(4096, 1) + std::string(4096, 2) + std::string(4096, 5) +
                           std::string(4096, 6) + std::string(3616, 7);

    return (expected == value) ? INSTALL_SUCCESS : INSTALL_ERROR;
  };

  TemporaryDir mount_dir;
  ASSERT_EQ(INSTALL_SUCCESS,
            StartFuseAndInstallPackage(std::string("@") + block_map.path, mount_dir.path, 10,
                                       start_installation_fuse, read_func));
}
