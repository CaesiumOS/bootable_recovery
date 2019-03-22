/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "fuse_provider.h"
#include "fuse_sideload.h"
#include "install.h"

TEST(FuseBlockMapTest, build_block_map) {
  TemporaryFile fake_block_device;
  std::vector<std::string> lines = {
    fake_block_device.path, "10000 4096", "3", "10 11", "20 21", "22 23",
  };

  TemporaryFile temp_file;
  android::base::WriteStringToFile(android::base::Join(lines, '\n'), temp_file.path);
  auto block_map_data = FuseBlockDataProvider::CreateFromBlockMap(temp_file.path, 4096);

  ASSERT_TRUE(block_map_data);
  ASSERT_EQ(10000, block_map_data->file_size());
  ASSERT_EQ(4096, block_map_data->fuse_block_size());
  ASSERT_EQ(RangeSet({ { 10, 11 }, { 20, 21 }, { 22, 23 } }), block_map_data->ranges());
}

TEST(FuseBlockMapTest, construct_read_ranges) {
  FuseBlockDataProvider block_map_data0(android::base::unique_fd(), 4096, 4096, 4096,
                                        RangeSet({ { 10, 11 } }));
  std::vector<std::pair<uint64_t, uint64_t>> expected = { { 40960, 45056 } };
  ASSERT_EQ(expected, block_map_data0.GetRangesToRead(0, 4096));
  expected = {};
  ASSERT_EQ(expected, block_map_data0.GetRangesToRead(50000, 1));

  FuseBlockDataProvider block_map_data1(android::base::unique_fd(), 12288, 4096, 4096,
                                        RangeSet({ { 10, 11 }, { 20, 21 }, { 30, 31 } }));
  expected = { { 81920, 81921 } };
  ASSERT_EQ(expected, block_map_data1.GetRangesToRead(4096, 1));
  expected = { { 81920, 86016 }, { 122880, 123784 } };
  ASSERT_EQ(expected, block_map_data1.GetRangesToRead(4096, 5000));

  FuseBlockDataProvider block_map_data2(android::base::unique_fd(), 20000, 4096, 4096,
                                        RangeSet({ { 10, 11 }, { 20, 24 } }));
  expected = { { 86015, 96015 } };
  ASSERT_EQ(expected, block_map_data2.GetRangesToRead(8191, 10000));
}
