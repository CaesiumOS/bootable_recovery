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

#include "updater/updater.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <list>
#include <string>
#include <vector>

#include <android-base/logging.h>
#include <android-base/stringprintf.h>
#include <android-base/strings.h>
#include <ziparchive/zip_archive.h>

#include <applypatch/applypatch.h>
#include "edify/expr.h"
#include "otafault/config.h"
#include "otautil/DirUtil.h"
#include "otautil/SysUtil.h"
#include "otautil/error_code.h"
#include "updater/blockimg.h"
#include "updater/install.h"

#include <android-base/file.h>
#include <android-base/test_utils.h>
#include <android-base/unique_fd.h>
#include <sparse/sparse.h>

// Where in the package we expect to find the edify script to execute.
// (Note it's "updateR-script", not the older "update-script".)
// static constexpr const char* SCRIPT_NAME = "META-INF/com/google/android/updater-script";

using std::string;

const string work_dir = "/usr/local/google/home/xunchang/1/tmp";
static constexpr const char* SCRIPT_NAME = "META-INF/com/google/android/updater-script";

static void UpdaterLogger(android::base::LogId /* id */, android::base::LogSeverity /* severity */,
                          const char* /* tag */, const char* /* file */, unsigned int /* line */,
                          const char* message) {
  fprintf(stdout, "%s\n", message);
}

static bool simg_to_img(const string& simg_path, const string& img_path) {
  android::base::unique_fd input(open(simg_path.c_str(), O_RDONLY));
  if (input == -1) {
    PLOG(ERROR) << "Failed to open sparse image path " << simg_path;
    return false;
  }

  android::base::unique_fd output(open(img_path.c_str(), O_WRONLY | O_TRUNC | O_BINARY));
  if (output == -1) {
    PLOG(ERROR) << "Failed to open output image path " << img_path;
    return false;
  }

  std::unique_ptr<sparse_file, decltype(&sparse_file_destroy)> s_file(
      sparse_file_import(input, true, false), sparse_file_destroy);
  if (!s_file) {
    LOG(ERROR) << "Failed to import";
    return false;
  }

  if (sparse_file_write(s_file.get(), output, false, false, false) < 0) {
    LOG(ERROR) << "Failed to write";
    return false;
  }

  return true;
}

static bool parse_build_prop(const string& prop_content,
                             std::unordered_map<string, string>* props) {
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
    props->emplace(key, value);
  }

  return true;
}

static bool parse_fstab(const string& fstab, std::unordered_map<string, string>* file_map,
                        std::list<TemporaryFile>* temp_files) {
  LOG(INFO) << "Start parsing build property\n";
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
      LOG(INFO) << "mount point '" << mount_point << "' does not start with '/'";
      continue;
    }

    string image_path = android::base::StringPrintf("%s/IMAGES/%s.img", work_dir.c_str(),
                                                    mount_point.substr(1).c_str());
    if (access(image_path.c_str(), R_OK) == -1) {
      LOG(WARNING) << "Failed to find " << image_path << ", skip this image.";
      continue;
    }

    temp_files->emplace_back(work_dir);
    string temp_file_path = temp_files->back().path;
    if (fs_type == "ext4" && !simg_to_img(image_path, temp_file_path)) {
      LOG(ERROR) << "Failed to convert " << image_path << " to sparse image.";
      continue;
    } else if (fs_type == "emmc") {
      string partition_content;
      if (!android::base::ReadFileToString(image_path, &partition_content)) {
        LOG(ERROR) << "Failed to read " << image_path;
      }
      if (!android::base::WriteStringToFile(partition_content, temp_file_path)) {
        LOG(ERROR) << "Failed to write contents of " << image_path << " to " << temp_file_path;
      }
    }

    file_map->emplace(blockdev, temp_file_path);
    LOG(INFO) << "mapped " << blockdev << " to " << temp_file_path;
  }

  return true;
}

static bool read_entry_to_string(ZipArchiveHandle za, const string& arcname, string* content) {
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

static bool set_up_source_target_files(ZipArchiveHandle src_tf_handle, const string& work_dir,
                                       std::unordered_map<string, string>* build_prop,
                                       std::unordered_map<string, string>* file_map,
                                       std::list<TemporaryFile>* temp_files) {
  CHECK(build_prop != nullptr && file_map != nullptr && temp_files != nullptr);

  string output_dir = work_dir + "/IMAGES";
  if (mkdir(output_dir.c_str(), 0700) != 0 && errno != EEXIST) {
    PLOG(ERROR) << "Failed to create " << output_dir;
    return false;
  }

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
                 << ErrorCodeString(ret);
      return false;
    }
  }

  string build_prop_content;
  if (!read_entry_to_string(src_tf_handle, "SYSTEM/build.prop", &build_prop_content)) {
    return false;
  }
  if (!parse_build_prop(build_prop_content, build_prop)) {
    LOG(ERROR) << "Failed to parse build prop in the package";
    return false;
  }

  string fstab_content;
  if (!read_entry_to_string(src_tf_handle, "RECOVERY/RAMDISK/etc/recovery.fstab", &fstab_content)) {
    return false;
  }
  if (!parse_fstab(fstab_content, file_map, temp_files)) {
    LOG(ERROR) << "Failed to parse fstab in the package";
    return false;
  }

  return true;
}

int main(int argc, char** argv) {
  // We don't have logcat yet under recovery. Update logs will always be written to stdout
  // (which is redirected to recovery.log).
  android::base::InitLogging(argv, &UpdaterLogger);

  if (argc != 3 && argc != 4) {
    LOG(ERROR) << "unexpected number of arguments: " << argc;
    return 1;
  }

  string source_target_file = argv[1];
  string package_filename = argv[2];

  std::unordered_map<string, string> build_prop;
  std::unordered_map<string, string> file_map;
  std::list<TemporaryFile> temp_files;

  ZipArchiveHandle src_tf_handle;
  int ret = OpenArchive(source_target_file.c_str(), &src_tf_handle);
  if (ret != 0) {
    LOG(ERROR) << "failed to open source target file " << source_target_file << ": "
               << ErrorCodeString(ret);
    CloseArchive(src_tf_handle);
    return 1;
  }
  if (!set_up_source_target_files(src_tf_handle, work_dir, &build_prop, &file_map, &temp_files)) {
    LOG(ERROR) << "Failed to prepare the source target file: " << source_target_file
               << " for ota update verification";
    CloseArchive(src_tf_handle);
    return 1;
  }

  CloseArchive(src_tf_handle);

  MemMapping map;
  if (!map.MapFile(package_filename)) {
    LOG(ERROR) << "failed to map package " << argv[3];
    return 1;
  }
  ZipArchiveHandle ota_package_handle;
  int open_err =
      OpenArchiveFromMemory(map.addr, map.length, package_filename.c_str(), &ota_package_handle);
  if (open_err != 0) {
    LOG(ERROR) << "failed to open package " << package_filename << ": "
               << ErrorCodeString(open_err);
    CloseArchive(ota_package_handle);
    return 1;
  }

  // Extract the script from the package.
  std::string script;
  if (!read_entry_to_string(ota_package_handle, SCRIPT_NAME, &script)) {
    LOG(ERROR) << "Failed to load updater script in " << package_filename;
    CloseArchive(ota_package_handle);
    return 1;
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
    return 6;
  }

  TemporaryFile src_back_up(work_dir);
  cache_temp_source = src_back_up.path;

  // Evaluate the parsed script.
  UpdaterInfo updater_info;
  updater_info.cmd_pipe = stderr;
  updater_info.package_zip = ota_package_handle;
  updater_info.version = 3;
  updater_info.package_zip_addr = map.addr;
  updater_info.package_zip_len = map.length;
  updater_info.blockdev_name_map = std::move(file_map);
  updater_info.prop_map = std::move(build_prop);

  State state(script, &updater_info);

  LOG(INFO) << "\nStart updater simulation of " << package_filename << std::endl;
  std::string result;
  bool status = Evaluate(&state, root, &result);

  if (!status) {
    if (state.errmsg.empty()) {
      LOG(ERROR) << "script aborted (no error message)";
    } else {
      LOG(ERROR) << "script aborted: " << state.errmsg;
    }
    LOG(ERROR) << "Failed to verify package " << package_filename;
    if (updater_info.package_zip) {
      CloseArchive(updater_info.package_zip);
    }
    return 7;
  }

  LOG(INFO) << "script succeeded, result: " << result << std::endl
            << "Successfully verified package " << package_filename;

  if (updater_info.package_zip) {
    CloseArchive(updater_info.package_zip);
  }

  return 0;
}
