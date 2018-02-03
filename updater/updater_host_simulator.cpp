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
#include <android-base/unique_fd.h>
#include <sparse/sparse.h>

#include "applypatch/applypatch.h"
#include "edify/expr.h"
#include "otautil/SysUtil.h"
#include "updater/blockimg.h"
#include "updater/install.h"
#include "updater/updater.h"

using std::string;

bool simg_to_img(const string& simg_path, const string& img_path) {
  android::base::unique_fd input(open(simg_path.c_str(), O_RDONLY));
  if (input == -1) {
    PLOG(ERROR) << "Failed to open sparse image path " << simg_path;
    return false;
  }

  android::base::unique_fd output(open(img_path.c_str(), O_WRONLY | O_TRUNC | O_BINARY));
  if (output == -1) {
    PLOG(ERROR) << "Failed to open output path for write " << img_path;
    return false;
  }

  std::unique_ptr<sparse_file, decltype(&sparse_file_destroy)> s_file(
      sparse_file_import(input, true, false), sparse_file_destroy);
  if (!s_file) {
    LOG(ERROR) << "Failed to import the sparse image " << simg_path;
    return false;
  }

  if (sparse_file_write(s_file.get(), output, false, false, false) < 0) {
    PLOG(ERROR) << "Failed to output the raw image file";
    return false;
  }

  return true;
}

bool unzip_source_images(ZipArchiveHandle src_tf_handle, const string& work_dir) {
  string image_dir = work_dir + "/IMAGES";
  if (mkdir(image_dir.c_str(), 0700) != 0 && errno != EEXIST) {
    PLOG(ERROR) << "Failed to create " << image_dir;
    return false;
  }

  // Iterate the files in the form "IMAGES/*.img" and extract them to the work_dir.
  void* cookie;
  ZipString prefix("IMAGES/");
  ZipString suffix(".img");
  int ret = StartIteration(src_tf_handle, &cookie, &prefix, &suffix);
  if (ret != 0) {
    LOG(ERROR) << "Failed to start iterating zip entries: " << ErrorCodeString(ret);
    return false;
  }
  std::unique_ptr<void, decltype(&EndIteration)> guard(cookie, EndIteration);

  ZipEntry img_entry;
  ZipString entry_name;
  while (Next(cookie, &img_entry, &entry_name) == 0) {
    string img_file_name = string(entry_name.name, entry_name.name + entry_name.name_length);
    string output_path = work_dir + "/" + img_file_name;
    android::base::unique_fd fd(open(output_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0660));
    if (fd == -1) {
      PLOG(ERROR) << "Failed to open " << output_path << " for write.";
      return false;
    }

    int status = ExtractEntryToFile(src_tf_handle, &img_entry, fd);
    if (status != 0) {
      LOG(ERROR) << "Failed to extract zip entry " << img_file_name << " : "
                 << ErrorCodeString(status);
      return false;
    }
  }

  return true;
}

bool parse_system_property(const string& prop_content,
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
  LOG(INFO) << "";

  return true;
}

bool mount_blockdev_to_temp_files(const string& fstab, const string& work_dir,
                                  std::unordered_map<string, string>* file_map,
                                  std::list<TemporaryFile>* temp_files) {
  LOG(INFO) << "Start parsing fstab\n";

  std::unordered_set<string> mounted_partitions;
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

    // We assume the extracted image is under work_dir/IMAGES.
    // TODO(xunchang) set up the radio images.
    string image_path = android::base::StringPrintf("%s/IMAGES/%s.img", work_dir.c_str(),
                                                    mount_point.substr(1).c_str());
    if (access(image_path.c_str(), R_OK) == -1) {
      LOG(WARNING) << "Failed to find " << image_path << ", skip this image.";
      continue;
    }

    temp_files->emplace_back(work_dir);
    string temp_file_path = temp_files->back().path;
    // Convert it to raw if we have a ext4 image.
    if (fs_type == "ext4") {
      if (!simg_to_img(image_path, temp_file_path)) {
        LOG(ERROR) << "Failed to convert " << image_path << " to sparse image.";
        continue;
      }
    } else if (fs_type == "emmc") {
      // Emmc images are usually not big, so we just make a copy.
      string partition_content;
      if (!android::base::ReadFileToString(image_path, &partition_content)) {
        PLOG(ERROR) << "Failed to read " << image_path;
      }
      if (!android::base::WriteStringToFile(partition_content, temp_file_path)) {
        PLOG(ERROR) << "Failed to write contents of " << image_path << " to " << temp_file_path;
      }
    } else {
      LOG(WARNING) << "Unsupported fs_type in " << line;
      continue;
    }

    mounted_partitions.emplace(mount_point);
    file_map->emplace(blockdev, temp_file_path);
    LOG(INFO) << "Mounted " << blockdev << " to " << temp_file_path;
  }

  // Make sure we always have a system image.
  // TODO(xunchang) assert the existence of other necessary images.
  if (mounted_partitions.find("/system") == mounted_partitions.end()) {
    LOG(ERROR) << "Failed to mount the system partition for source build.";
    return false;
  }

  for (const auto& partitions : mounted_partitions) {
    LOG(INFO) << "Mounted: " << partitions;
  }

  return true;
}

bool read_entry_to_string(ZipArchiveHandle za, const string& arcname, string* content) {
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

bool set_up_source_target_files(ZipArchiveHandle src_tf_handle, const string& work_dir,
                                std::unordered_map<string, string>* build_prop,
                                std::unordered_map<string, string>* file_map,
                                std::list<TemporaryFile>* temp_files) {
  CHECK(build_prop != nullptr && file_map != nullptr && temp_files != nullptr);

  if (!unzip_source_images(src_tf_handle, work_dir)) {
    LOG(ERROR) << "Failed to set up source image files.";
    return false;
  }

  string build_prop_content;
  if (!read_entry_to_string(src_tf_handle, "SYSTEM/build.prop", &build_prop_content)) {
    return false;
  }
  if (!parse_system_property(build_prop_content, build_prop)) {
    LOG(ERROR) << "Failed to parse build prop in the package";
    return false;
  }

  string fstab_content;
  if (!read_entry_to_string(src_tf_handle, "RECOVERY/RAMDISK/etc/recovery.fstab", &fstab_content)) {
    return false;
  }
  if (!mount_blockdev_to_temp_files(fstab_content, work_dir, file_map, temp_files)) {
    LOG(ERROR) << "Failed to mount the block devices for source build.";
    return false;
  }

  for (const auto& pair : *file_map) {
    string img_path = work_dir + "/" + pair.first;
    if (unlink(img_path.c_str()) == -1) {
      PLOG(ERROR) << "Failed to unlink " << img_path;
    }
  }
  string img_dir = work_dir + "/IMAGES";
  if (rmdir(img_dir.c_str()) == -1) {
    PLOG(ERROR) << "Failed to remove " << img_dir;
  }

  return true;
}

bool simulate_update(const string& src_tf_name, const string& ota_package_name,
                     const string& work_dir, ErrorCode* error_code, CauseCode* cause_code) {
  LOG(INFO) << "Parsing the source target-file " << src_tf_name;

  ZipArchiveHandle src_tf_handle;
  int ret = OpenArchive(src_tf_name.c_str(), &src_tf_handle);
  if (ret != 0) {
    LOG(ERROR) << "failed to open source target file " << src_tf_name << ": "
               << ErrorCodeString(ret);
    CloseArchive(src_tf_handle);
    return false;
  }

  // Parse the source zip to mimic the system props and block devices.
  std::unordered_map<string, string> build_prop;
  std::unordered_map<string, string> file_map;
  std::list<TemporaryFile> temp_files;
  if (!set_up_source_target_files(src_tf_handle, work_dir, &build_prop, &file_map, &temp_files)) {
    LOG(ERROR) << "Failed to prepare the source target file: " << src_tf_name
               << " for ota update simulation";
    CloseArchive(src_tf_handle);
    return false;
  }

  CloseArchive(src_tf_handle);

  // Parse the ota update package.
  MemMapping map;
  if (!map.MapFile(ota_package_name)) {
    LOG(ERROR) << "failed to map package " << ota_package_name;
    return false;
  }
  ZipArchiveHandle ota_package_handle;
  int open_err =
      OpenArchiveFromMemory(map.addr, map.length, ota_package_name.c_str(), &ota_package_handle);
  if (open_err != 0) {
    LOG(ERROR) << "failed to open package " << ota_package_name << ": "
               << ErrorCodeString(open_err);
    CloseArchive(ota_package_handle);
    return false;
  }

  // Extract the script from the package.
  std::string script;
  if (!read_entry_to_string(ota_package_handle, "META-INF/com/google/android/updater-script",
                            &script)) {
    LOG(ERROR) << "Failed to load updater script in " << ota_package_name;
    CloseArchive(ota_package_handle);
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
    CloseArchive(ota_package_handle);
    return false;
  }

  TemporaryFile temp_cmd;
  std::unique_ptr<FILE, decltype(&fclose)> cmd_pipe(fdopen(temp_cmd.release(), "w+"), fclose);

  // Set up the update state.
  UpdaterInfo updater_info;
  updater_info.cmd_pipe = cmd_pipe.get();
  updater_info.package_zip = ota_package_handle;
  updater_info.version = 3;
  updater_info.package_zip_addr = map.addr;
  updater_info.package_zip_len = map.length;
  updater_info.blockdev_name_map = std::move(file_map);
  updater_info.prop_map = std::move(build_prop);

  State state(script, &updater_info);

  LOG(INFO) << "\nStart updater simulation of " << ota_package_name << std::endl;

  // Set up the mock directories.
  TemporaryFile src_back_up(work_dir);
  cache_temp_source = src_back_up.path;
  TemporaryDir stash_dir;
  stash_directory_base = stash_dir.path;

  // Evaluate the parsed script.
  std::string result;
  bool status = Evaluate(&state, root, &result);

  if (updater_info.package_zip) {
    CloseArchive(updater_info.package_zip);
  }

  // If simulation failed, set up the error_code and cause_code and return false.
  if (!status) {
    LOG(ERROR) << "\nscript aborted: " << state.errmsg << "\nFailed to simulate ota package "
               << ota_package_name;
    const std::vector<std::string> lines = android::base::Split(state.errmsg, "\n");
    for (const std::string& line : lines) {
      if (!line.empty() && line[0] == 'E' &&
          sscanf(line.c_str(), "E%d: ", &state.error_code) != 1) {
        LOG(ERROR) << "Failed to parse error code: [" << line << "]";
      }
    }

    *error_code = state.error_code;
    *cause_code = state.cause_code;
    return false;
  }

  LOG(INFO) << "\nscript succeeded, result: " << result;
  if (!state.errmsg.empty()) {
    LOG(WARNING) << "\nSimulation succeeds with warnings:" << std::endl << state.errmsg;
  } else {
    LOG(INFO) << "\nSuccessfully simulated update " << ota_package_name;
  }

  return true;
}
