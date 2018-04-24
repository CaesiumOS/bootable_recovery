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

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "updater/updater_host_simulator.h"

#include <unordered_set>
#include <vector>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/stringprintf.h>
#include <android-base/strings.h>
#include <openssl/sha.h>
#include <sparse/sparse.h>

#include "applypatch/applypatch.h"
#include "edify/expr.h"
#include "otautil/print_sha1.h"
#include "updater/blockimg.h"
#include "updater/install.h"

using std::string;

bool UpdaterSimulator::SimgToImg(int input_fd, int output_fd) {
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

bool UpdaterSimulator::ParseSystemProperty(const string& prop_content,
                                           std::unordered_map<string, string>* props_map) {
  LOG(INFO) << "Start parsing build property\n";
  std::vector<string> lines = android::base::Split(prop_content, "\n");
  for (const auto& line : lines) {
    if (line.empty() || line[0] == '#') continue;
    if (line.find('=') == string::npos) continue;

    std::vector<string> tokens = android::base::Split(line, "=");
    if (tokens.size() != 2) {
      LOG(WARNING) << "Unexpected build property format in " << line;
      continue;
    }

    string key = android::base::Trim(tokens[0]);
    string value = android::base::Trim(tokens[1]);
    LOG(INFO) << key << ": " << value;
    props_map->emplace(key, value);
  }

  return true;
}

bool UpdaterSimulator::ReadEntryToString(ZipArchiveHandle za, const string& arcname,
                                         string* content) {
  ZipString entry_name(arcname.c_str());
  ZipEntry entry;
  int find_err = FindEntry(za, entry_name, &entry);
  if (find_err != 0) {
    LOG(ERROR) << "failed to find " << arcname << " in the package: " << ErrorCodeString(find_err);
    return false;
  }

  content->resize(entry.uncompressed_length);
  int extract_err = ExtractToMemory(za, &entry, reinterpret_cast<uint8_t*>(&content->at(0)),
                                    entry.uncompressed_length);
  if (extract_err != 0) {
    LOG(ERROR) << "failed to read script from package: " << ErrorCodeString(extract_err);
    return false;
  }

  return true;
}

bool UpdaterSimulator::ParseFstab(const std::string& fstab,
                                  std::vector<std::vector<std::string>>* partition_info) {
  LOG(INFO) << "Start parsing fstab\n";
  std::vector<string> lines = android::base::Split(fstab, "\n");
  for (const auto& line : lines) {
    if (line.empty() || line[0] == '#') continue;

    // <block_device>  <mount_point>  <fs_type>  <mount_flags>  optional:<fs_mgr_flags>
    std::vector<string> tokens;
    size_t base = 0;
    size_t found;
    while (true) {
      found = line.find_first_of(" ", base);
      if (found != base) {
        tokens.push_back(line.substr(base, found - base));
      }
      if (found == line.npos) break;
      base = found + 1;
    }

    if (tokens.size() != 4 && tokens.size() != 5) {
      LOG(ERROR) << "Unexpected token size: " << tokens.size() << std::endl
                 << "Error parsing fstab line: " << line;
      return false;
    }

    const string& blockdev = tokens[0];
    const string& mount_point = tokens[1];
    const string& fs_type = tokens[2];
    if (!android::base::StartsWith(mount_point, "/")) {
      LOG(WARNING) << "mount point '" << mount_point << "' does not start with '/'";
      continue;
    }

    // The simulator only supports ext4 and emmc for now.
    if (fs_type != "ext4" && fs_type != "emmc") {
      LOG(WARNING) << "Unsupported fs_type in " << line;
      continue;
    }

    partition_info->push_back({ blockdev, mount_point, fs_type });
  }

  return true;
}

bool UpdaterSimulator::GetFileSha1(int fd, std::string* sha1) {
  off64_t file_size = lseek64(fd, 0, SEEK_END);
  if (file_size == -1) {
    PLOG(ERROR) << "Failed to lseek64 on the fd when calculating file sha1";
    return false;
  }

  if (lseek64(fd, 0, SEEK_SET) == -1) {
    PLOG(ERROR) << "Failed to lseek64 on the fd when calculating file sha1";
    return false;
  }

  SHA_CTX ctx;
  SHA1_Init(&ctx);

  int8_t buffer[32768];
  while (file_size > 0) {
    size_t to_read = std::min<size_t>(sizeof(buffer), file_size);
    ssize_t ret = TEMP_FAILURE_RETRY(read(fd, buffer, to_read));
    if (ret == -1) {
      PLOG(ERROR) << "Failed to read " << to_read << " bytes when calculating file sha1";
      return false;
    }

    file_size -= ret;
    SHA1_Update(&ctx, buffer, ret);
  }
  uint8_t digest[SHA_DIGEST_LENGTH];
  SHA1_Final(digest, &ctx);

  *sha1 = print_sha1(digest);
  return true;
}

UpdaterSimulator::~UpdaterSimulator() {
  if (src_tf_handle_) {
    CloseArchive(src_tf_handle_);
  }

  if (ota_package_handle_) {
    CloseArchive(ota_package_handle_);
  }
}

bool UpdaterSimulator::Init() {
  // Open the source target-file.
  int ret = OpenArchive(src_tf_path_.c_str(), &src_tf_handle_);
  if (ret != 0) {
    LOG(ERROR) << "failed to open source target file " << src_tf_path_ << ": "
               << ErrorCodeString(ret);
    return false;
  }

  if (!MockSourceDeviceFromTargetFiles()) {
    LOG(ERROR) << "Failed to prepare the source target file: " << src_tf_path_
               << " for ota update simulation";
    return false;
  }

  // Map the ota update package to memory.
  if (!mapped_ota_package_.MapFile(ota_package_path_)) {
    LOG(ERROR) << "failed to map package " << ota_package_path_;
    return false;
  }

  int open_err = OpenArchiveFromMemory(mapped_ota_package_.addr, mapped_ota_package_.length,
                                       ota_package_path_.c_str(), &ota_package_handle_);
  if (open_err != 0) {
    LOG(ERROR) << "failed to open package " << ota_package_path_ << ": "
               << ErrorCodeString(open_err);
    return false;
  }

  return true;
}

bool UpdaterSimulator::SimulateUpdate() {
  // Extract the script from the package.
  std::string script;
  if (!ReadEntryToString(ota_package_handle_, "META-INF/com/google/android/updater-script",
                         &script)) {
    LOG(ERROR) << "Failed to load updater script in " << ota_package_path_;
    return false;
  }

  // Configure edify's functions.
  RegisterBuiltins();
  RegisterInstallFunctions();
  RegisterBlockImageFunctions();

  // Parse the script.
  std::unique_ptr<Expr> root;
  int error_count = 0;
  int error = parse_string(script.c_str(), &root, &error_count);
  if (error != 0 || error_count > 0) {
    LOG(ERROR) << error_count << " parse errors";
    return false;
  }

  TemporaryFile temp_cmd;
  std::unique_ptr<FILE, decltype(&fclose)> cmd_pipe(fdopen(temp_cmd.release(), "w+"), fclose);

  // Set up the update state.
  UpdaterInfo updater_info;
  updater_info.cmd_pipe = cmd_pipe.get();
  updater_info.package_zip = ota_package_handle_;
  updater_info.version = 3;
  updater_info.package_zip_addr = mapped_ota_package_.addr;
  updater_info.blockdev_name_map = blockdev_map_;
  updater_info.prop_map = build_props_;

  State state(script, &updater_info);

  LOG(INFO) << "\nStart updater simulation of " << ota_package_path_ << std::endl;

  // Set up the mock directories.
  TemporaryFile temp_src_back_up(work_dir_);
  cache_temp_source = temp_src_back_up.path;
  TemporaryFile temp_last_command(work_dir_);
  last_command_file = temp_last_command.path;
  TemporaryDir temp_stash_dir;
  stash_directory_base = temp_stash_dir.path;

  // Evaluate the parsed script.
  std::string result;
  bool status = Evaluate(&state, root, &result);

  // If simulation failed, set up the error_code and cause_code and return false.
  if (!status) {
    LOG(ERROR) << "\nscript aborted: " << state.errmsg << "\nFailed to simulate ota package "
               << ota_package_path_;
    const std::vector<std::string> lines = android::base::Split(state.errmsg, "\n");
    for (const std::string& line : lines) {
      if (!line.empty() && line[0] == 'E' &&
          sscanf(line.c_str(), "E%d: ", &state.error_code) != 1) {
        LOG(ERROR) << "Failed to parse error code: [" << line << "]";
      }
    }

    error_code_ = state.error_code;
    cause_code_ = state.cause_code;
    return false;
  }

  LOG(INFO) << "\nscript succeeded, result: " << result;
  if (!state.errmsg.empty()) {
    LOG(WARNING) << "\nSimulation succeeds with warnings:" << std::endl << state.errmsg;
  } else {
    LOG(INFO) << "\nSuccessfully simulated update " << ota_package_path_;
  }

  return true;
}

bool UpdaterSimulator::ValidateBlockDevice(const std::string& blockdev_name) {
  CHECK(blockdev_map_.find(blockdev_name) != blockdev_map_.end());

  string mount_point = blockdev_map_.at(blockdev_name).mount_point;
  string arcname = "IMAGES" + mount_point + ".img";
  ZipString entry_name(arcname.c_str());
  ZipEntry img_entry;
  if (FindEntry(tgt_tf_handle_, entry_name, &img_entry) != 0) {
    LOG(ERROR) << "Failed to find the image entry in target tf: " << arcname;
    return false;
  }

  return true;
}

bool UpdaterSimulator::ExtractSourceImages(
    const std::vector<std::vector<std::string>>& partition_info) {
  // Iterate the mount point name in |partition_map|, look for the images in source zip under
  // "IMAGES/*.img" and extract them to the temp files.
  std::unordered_set<string> mounted_partitions;
  for (const auto& info : partition_info) {
    CHECK_EQ(static_cast<size_t>(3), info.size());
    const string& blockdev_name = info[0];
    const string& mount_point = info[1];
    const string& fs_type = info[2];

    string arcname = "IMAGES" + mount_point + ".img";
    ZipString entry_name(arcname.c_str());
    ZipEntry img_entry;
    if (FindEntry(src_tf_handle_, entry_name, &img_entry) != 0) {
      LOG(WARNING) << "Failed to find the image entry in the target file: " << arcname;
      continue;
    }

    temp_files_.emplace_back(work_dir_);
    // We don't need extra work for 'emmc'; use the image file as the block device.
    if (fs_type == "emmc") {
      int status = ExtractEntryToFile(src_tf_handle_, &img_entry, temp_files_.back().fd);
      if (status != 0) {
        LOG(ERROR) << "Failed to extract zip entry " << arcname << " : " << ErrorCodeString(status);
        return false;
      }
    } else {  // ext4
      TemporaryFile raw_image(work_dir_);
      int status = ExtractEntryToFile(src_tf_handle_, &img_entry, raw_image.fd);
      if (status != 0) {
        LOG(ERROR) << "Failed to extract zip entry " << arcname << " : " << ErrorCodeString(status);
        return false;
      }

      // Convert the sparse image to raw.
      LOG(INFO) << "Converting the sparse image " << mount_point << " to raw.";
      if (!SimgToImg(raw_image.fd, temp_files_.back().fd)) {
        LOG(ERROR) << "Failed to convert " << mount_point << " to raw.";
        return false;
      }
    }

    LOG(INFO) << "Mounted " << mount_point << "\nMapping: " << blockdev_name << " to "
              << temp_files_.back().path;

    blockdev_map_.emplace(blockdev_name,
                          MockedBlockDevice(blockdev_name, mount_point, temp_files_.back().path));
    mounted_partitions.emplace(mount_point);
  }

  // Make sure we always have a system image.
  // TODO(xunchang) assert the existence of other necessary images.
  if (mounted_partitions.find("/system") == mounted_partitions.end()) {
    LOG(ERROR) << "Failed to mount the system partition for source build.";
    return false;
  }

  return true;
}

bool UpdaterSimulator::MockSourceDeviceFromTargetFiles() {
  LOG(INFO) << "Parsing the source target-file: " << src_tf_path_;

  // Parse the source zip to mock the system props and block devices.
  string build_prop_content;
  if (!ReadEntryToString(src_tf_handle_, "SYSTEM/build.prop", &build_prop_content)) {
    return false;
  }
  if (!ParseSystemProperty(build_prop_content, &build_props_)) {
    LOG(ERROR) << "Failed to parse build prop in the package";
    return false;
  }

  string fstab_content;
  if (!ReadEntryToString(src_tf_handle_, "RECOVERY/RAMDISK/etc/recovery.fstab", &fstab_content)) {
    return false;
  }

  std::vector<std::vector<string>> partition_info;
  if (!ParseFstab(fstab_content, &partition_info)) {
    LOG(ERROR) << "Failed to mount the block devices for source build.";
    return false;
  }

  if (!ExtractSourceImages(partition_info)) {
    LOG(ERROR) << "Failed to set up source image files.";
    return false;
  }

  return true;
}
