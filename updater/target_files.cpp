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

#include "updater/target_files.h"

#include <unistd.h>

#include <algorithm>
#include <memory>
#include <string_view>
#include <vector>

#include <android-base/logging.h>
#include <android-base/strings.h>
#include <sparse/sparse.h>

static bool SimgToImg(int input_fd, int output_fd) {
  if (lseek64(input_fd, 0, SEEK_SET) == -1) {
    PLOG(ERROR) << "Failed to lseek64 on the input sparse image";
    return false;
  }

  if (lseek64(input_fd, 0, SEEK_SET) == -1) {
    PLOG(ERROR) << "Failed to lseek64 on the output raw image";
    return false;
  }

  std::unique_ptr<sparse_file, decltype(&sparse_file_destroy)> s_file(
      sparse_file_import(input_fd, true, false), sparse_file_destroy);
  if (!s_file) {
    LOG(ERROR) << "Failed to import the sparse image.";
    return false;
  }

  if (sparse_file_write(s_file.get(), output_fd, false, false, false) < 0) {
    PLOG(ERROR) << "Failed to output the raw image file.";
    return false;
  }

  return true;
}

static bool ParsePropertyFile(const std::string_view prop_content,
                              std::map<std::string, std::string, std::less<>>* props_map) {
  LOG(INFO) << "Start parsing build property\n";
  std::vector<std::string> lines = android::base::Split(std::string(prop_content), "\n");
  for (const auto& line : lines) {
    if (line.empty() || line[0] == '#') continue;
    if (line.find('=') == std::string::npos) continue;

    std::vector<std::string> tokens = android::base::Split(line, "=");
    if (tokens.size() != 2) {
      LOG(WARNING) << "Unexpected build property format in " << line;
      continue;
    }

    std::string key = android::base::Trim(tokens[0]);
    std::string value = android::base::Trim(tokens[1]);
    LOG(INFO) << key << ": " << value;
    props_map->emplace(key, value);
  }

  return true;
}

static bool ReadEntryToString(ZipArchiveHandle za, const std::string_view entry_name,
                              std::string* content) {
  ZipEntry entry;
  if (auto find_err = FindEntry(za, entry_name, &entry); find_err != 0) {
    LOG(ERROR) << "failed to find " << entry_name
               << " in the package: " << ErrorCodeString(find_err);
    return false;
  }

  content->resize(entry.uncompressed_length);
  if (auto extract_err = ExtractToMemory(za, &entry, reinterpret_cast<uint8_t*>(&content->at(0)),
                                         entry.uncompressed_length);
      extract_err != 0) {
    LOG(ERROR) << "failed to read script from package: " << ErrorCodeString(extract_err);
    return false;
  }

  return true;
}

static bool ParseFstab(const std::string_view fstab, std::vector<MountInfo>* mount_info) {
  LOG(INFO) << "parsing fstab\n";
  std::vector<std::string> lines = android::base::Split(std::string(fstab), "\n");
  for (const auto& line : lines) {
    if (line.empty() || line[0] == '#') continue;

    // <block_device>  <mount_point>  <fs_type>  <mount_flags>  optional:<fs_mgr_flags>
    std::vector<std::string> tokens = android::base::Split(line, " ");
    tokens.erase(std::remove(tokens.begin(), tokens.end(), ""), tokens.end());
    if (tokens.size() != 4 && tokens.size() != 5) {
      LOG(ERROR) << "Unexpected token size: " << tokens.size() << std::endl
                 << "Error parsing fstab line: " << line;
      return false;
    }

    const auto& blockdev = tokens[0];
    const auto& mount_point = tokens[1];
    const auto& fs_type = tokens[2];
    if (!android::base::StartsWith(mount_point, "/")) {
      LOG(WARNING) << "mount point '" << mount_point << "' does not start with '/'";
      continue;
    }

    // The simulator only supports ext4 and emmc for now.
    if (fs_type != "ext4" && fs_type != "emmc") {
      LOG(WARNING) << "Unsupported fs_type in " << line;
      continue;
    }

    mount_info->emplace_back(blockdev, mount_point, fs_type);
  }

  return true;
}

std::pair<bool, bool> TargetFiles::ExtractImage(const MountInfo& mount_info,
                                                const std::string_view directory) {
  auto entry_name = std::string(directory) + mount_info.mount_point + ".img";
  ZipEntry img_entry;
  if (FindEntry(handle_, entry_name, &img_entry) != 0) {
    LOG(WARNING) << "Failed to find the image entry in the target file: " << entry_name;
    return { false, true };
  }

  temp_files_.emplace_back(work_dir_);
  const auto& image_file = temp_files_.back();

  // We don't need extra work for 'emmc'; use the image file as the block device.
  if (mount_info.fs_type == "emmc") {
    int status = ExtractEntryToFile(handle_, &img_entry, image_file.fd);
    if (status != 0) {
      LOG(ERROR) << "Failed to extract zip entry " << entry_name << " : "
                 << ErrorCodeString(status);
      return { false, false };
    }
  } else {  // ext4
    TemporaryFile sparse_image(work_dir_);
    int status = ExtractEntryToFile(handle_, &img_entry, sparse_image.fd);
    if (status != 0) {
      LOG(ERROR) << "Failed to extract zip entry " << entry_name << " : "
                 << ErrorCodeString(status);
      return { false, false };
    }

    // Convert the sparse image to raw.
    if (!SimgToImg(sparse_image.fd, image_file.fd)) {
      LOG(ERROR) << "Failed to convert " << mount_info.mount_point << " to raw.";
      // return { false, false };
      CHECK_EQ(0, ExtractEntryToFile(handle_, &img_entry, image_file.fd));
    }
  }

  LOG(INFO) << "Mounted " << mount_info.mount_point << "\nMapping: " << mount_info.blockdev_name
            << " to " << image_file.path;

  blockdev_map_.emplace(
      mount_info.blockdev_name,
      MockBlockDevice(mount_info.blockdev_name, mount_info.mount_point, image_file.path));

  return { true, true };
}

bool TargetFiles::Parse() {
  if (auto ret = OpenArchive(path_.c_str(), &handle_); ret != 0) {
    LOG(ERROR) << "failed to open source target file " << path_ << ": " << ErrorCodeString(ret);
    return false;
  }

  // Parse the source zip to mock the system props and block devices.
  std::string build_prop_content;
  if (!ReadEntryToString(handle_, "SYSTEM/build.prop", &build_prop_content)) {
    return false;
  }
  if (!ParsePropertyFile(build_prop_content, &build_props_)) {
    LOG(ERROR) << "Failed to parse build prop in the package";
    return false;
  }

  // Extract the image files
  std::string fstab_content;
  if (!ReadEntryToString(handle_, "RECOVERY/RAMDISK/etc/recovery.fstab", &fstab_content) &&
      !ReadEntryToString(handle_, "RECOVERY/RAMDISK/system/etc/recovery.fstab", &fstab_content)) {
    return false;
  }

  std::vector<MountInfo> mount_info;
  if (!ParseFstab(fstab_content, &mount_info)) {
    LOG(ERROR) << "Failed to mount the block devices for source build.";
    return false;
  }

  for (const auto& info : mount_info) {
    for (const auto& directory : { "IMAGES", "RADIO" }) {
      auto [found, status] = ExtractImage(info, directory);
      if (!status) {
        LOG(ERROR) << "Failed to set up source image files.";
        return false;
      }

      if (found) break;
    }
  }

  return true;
}

std::string TargetFiles::GetProperty(const std::string_view key,
                                     const std::string_view default_value) const {
  auto entry = build_props_.find(key);
  if (entry == build_props_.end()) {
    LOG(WARNING) << "Failed to find property: " << key;
    return std::string(default_value);
  }

  return entry->second;
}

std::string TargetFiles::FindBlockDeviceName(const std::string_view name) const {
  auto entry = blockdev_map_.find(name);
  if (entry == blockdev_map_.end()) {
    LOG(WARNING) << "Failed to find path to block device " << name;
    return "";
  }

  return entry->second.mounted_file_path;
}
