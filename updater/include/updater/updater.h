/*
 * Copyright (C) 2009 The Android Open Source Project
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

#ifndef _UPDATER_UPDATER_H_
#define _UPDATER_UPDATER_H_

#include <stdio.h>

#include <string>
#include <unordered_map>

#include <ziparchive/zip_archive.h>

#ifndef __android__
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
  std::string mounted_file_path;
  bool updated;
};

#endif

class UpdaterInfo {
 public:
#ifndef __ANDROID__
  // Map from the blockdev name to the mocked block device, host simulation only.
  std::unordered_map<std::string, MockedBlockDevice> blockdev_name_map;
  // Map to store the system props, host simulation only.
  std::unordered_map<std::string, std::string> prop_map;

  bool FindMockedBlockDevice(const std::string& block_device, std::string* mounted_file_path);
#endif

  FILE* cmd_pipe;
  ZipArchiveHandle package_zip;
  int version;

  uint8_t* package_zip_addr;
};

struct selabel_handle;
extern struct selabel_handle *sehandle;

#endif  // __ANDROID__
