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

#ifndef _UPDATER_MOCK_BLOCK_DEVICE_H_
#define _UPDATER_MOCK_BLOCK_DEVICE_H_

#include <string>

// This class serves as the aggregation the mocked block device information during updater
// simulation. In specific, it has the name of the block device, its mount point, and the path to
// the temporary file that mocks this block device. It also has a field to indicate if this block
// device has been written during the simulation.
class MockedBlockDevice {
 public:
  MockedBlockDevice(const std::string& block_device, const std::string& mount_point,
                    const std::string& temp_file_path)
      : blockdev_name(block_device),
        mount_point(mount_point),
        mounted_file_path(temp_file_path),
        updated(false) {}

  std::string blockdev_name;
  std::string mount_point;
  std::string mounted_file_path;  // path to the temp file that mocks the block device
  bool updated;  // Set to true if this block device has been written during the simulation
};

#endif  // _UPDATER_MOCK_BLOCK_DEVICE_H_
