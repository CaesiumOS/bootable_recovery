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

#pragma once

#include <list>
#include <string>
#include <unordered_map>
#include <vector>

#include <android-base/file.h>
#include <ziparchive/zip_archive.h>

// This class serves as the aggregation the mocked block device information during updater
// simulation. In specific, it has the name of the block device, its mount point, and the path to
// the temporary file that mocks this block device. It also has a field to indicate if this block
// device has been written during the simulation.
class MockBlockDevice {
 public:
  MockBlockDevice(const std::string& block_device, const std::string& mount_point,
                  const std::string& temp_file_path)
      : blockdev_name(block_device), mount_point(mount_point), mounted_file_path(temp_file_path) {}

  std::string blockdev_name;
  std::string mount_point;
  std::string mounted_file_path;  // path to the temp file that mocks the block device
};

class MountInfo {
 public:
  MountInfo(const std::string& blockdev_name, const std::string& mount_point,
            const std::string& fs_type)
      : blockdev_name(blockdev_name), mount_point(mount_point), fs_type(fs_type) {}

  std::string blockdev_name;
  std::string mount_point;
  std::string fs_type;
};

class TargetFiles {
 public:
  TargetFiles(const std::string& path, const std::string& work_dir)
      : path_(path), work_dir_(work_dir) {}

  bool ExtractImage(const MountInfo& mount_info);

  bool ParseAndExtractImages();

  std::string GetProperty(const std::string& key, const std::string& default_value) const;

  std::string FindBlockDeviceName(const std::string& name) const;

 private:
  std::string path_;
  ZipArchiveHandle handle_;

  // A map to mock the system properties.
  std::unordered_map<std::string, std::string> build_props_;
  // Mock the block device on source build by mapping the blockdev_name to the MockBlockDevice
  // class.
  std::unordered_map<std::string, MockBlockDevice> blockdev_map_;

  std::list<TemporaryFile> temp_files_;
  std::string work_dir_;
};
