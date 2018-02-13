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

#ifndef _UPDATER_UPDATER_HOST_H_
#define _UPDATER_UPDATER_HOST_H_

#include <stdio.h>

#include <string>
#include <unordered_map>

#include <ziparchive/zip_archive.h>

class MockBlockDevice;

// This class is similar to the updater info on device; except that it also handles the
// lookup of the mocked block device.
class UpdaterInfo {
 public:
  // Map from the blockdev name to the mocked block device, host simulation only.
  std::unordered_map<std::string, MockBlockDevice> blockdev_name_map;
  // Map to store the system props, host simulation only.
  std::unordered_map<std::string, std::string> prop_map;

  // Find the temp file associated with the |block_device| for updater simulation. Return true if
  // such file exists, and put the result in |mounted_file_path|.
  bool FindMockBlockDevice(const std::string& block_device, std::string* mounted_file_path);

  FILE* cmd_pipe;
  ZipArchiveHandle package_zip;
  int version;

  uint8_t* package_zip_addr;
  size_t package_zip_len;
};

#endif  // _UPDATER_UPDATER_HOST_H_
