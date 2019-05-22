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
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include <android-base/file.h>
#include <ziparchive/zip_archive.h>

// This class serves as the aggregation the mocked block device information during updater
// simulation. In specific, it has the name of the block device, its mount point, and the path to
// the temporary file that mocks this block device.
class MockBlockDevice {
 public:
  MockBlockDevice(std::string block_device, std::string mount_point, std::string temp_file_path)
      : blockdev_name(std::move(block_device)),
        mount_point(std::move(mount_point)),
        mounted_file_path(std::move(temp_file_path)) {}

  std::string blockdev_name;
  std::string mount_point;
  std::string mounted_file_path;  // path to the temp file that mocks the block device
};

// This class represents the mount information for each line in a fstab file.
class MountInfo {
 public:
  MountInfo(std::string blockdev_name, std::string mount_point, std::string fs_type)
      : blockdev_name(std::move(blockdev_name)),
        mount_point(std::move(mount_point)),
        fs_type(std::move(fs_type)) {}

  std::string blockdev_name;
  std::string mount_point;
  std::string fs_type;
};

// This class parses a given target file for the build properties and image files. Then it creates
// and maintains the temporary files to simulate the block devices on host.
class TargetFiles {
 public:
  TargetFiles(std::string path, bool extracted_input, std::string work_dir)
      : path_(std::move(path)), extracted_input_(extracted_input), work_dir_(std::move(work_dir)) {}

  // Parses the input target file (or extracted directory), reads the build properties and sets up
  // the source image files.
  bool Parse();
  // Returns the value of the build properties.
  std::string GetProperty(const std::string_view key, const std::string_view default_value) const;
  // Returns the path to the mock block device.
  std::string FindBlockDeviceName(const std::string_view name) const;

 private:
  // Extracts the image file |entry_name|. Returns true on success.
  bool ExtractImage(const std::string_view entry_name, const MountInfo& mount_info);

  // Wrapper functions to read the entry from either the zipped target-file, or the extracted input
  // directory.
  bool EntryExists(const std::string_view name);
  bool ReadEntryToString(const std::string_view name, std::string* content);
  bool ExtractEntryToTempFile(const std::string_view name, TemporaryFile* temp_file);

  std::string path_;      // Path to the zipped target-file or an extracted directory.
  bool extracted_input_;  // True if the target-file has been extracted.
  ZipArchiveHandle handle_{ nullptr };

  // A map to store the system properties during simulation.
  std::map<std::string, std::string, std::less<>> build_props_;
  // A map from the blockdev_name to the MockBlockDevice object, which contains the path to the
  // temporary file.
  std::map<std::string, MockBlockDevice, std::less<>> blockdev_map_;

  // The properties under META/misc_info.txt
  std::map<std::string, std::string, std::less<>> misc_info_;

  std::list<TemporaryFile> temp_files_;
  std::string work_dir_;  // A temporary directory to store the extracted image files
};
